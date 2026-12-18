# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Linux counterpart to process_checks.ps1. Input is in Host incident order."""

import re


PREP = "rendering:render_prep"
RENDER = "rendering:rendering"
COORDINATOR = "rendering:host"
HOST = "executable:host"


def require(condition, reason):
    if not condition:
        raise RuntimeError(reason)


def count(events, text, expected):
    actual = events.count(text)
    require(actual == expected, f"expected {expected} occurrences of {text}, got {actual}")


def one(events, sender, pattern, level="info"):
    matches = list(re.finditer(rf"^\[\d+\] \[{sender}\] \[{level}:event\] \[[^]\n]+\] {pattern}$",
                               events, re.MULTILINE))
    require(len(matches) == 1, f"expected one [{sender}] {pattern}, got {len(matches)}")
    return matches[0]


def ordered(*matches):
    for earlier, later in zip(matches, matches[1:]):
        require(earlier.start() < later.start(), f"expected {earlier[0]} before {later[0]}")


class Worker:
    def __init__(self, events, sender, instance):
        self.sender = sender
        self.start = one(events, sender, rf"Rendering worker started instance {instance} endpoint ([1-9]\d*) native ([1-9]\d*)")
        self.endpoint, self.native = self.start.groups()
        self.identity = f"instance {instance} endpoint {self.endpoint}"
        self.stop = one(events, sender, rf"Rendering worker stop endpoint {self.endpoint} token (\d+) preparation (\d+)")
        self.token, self.preparation = self.stop.groups()
        self.destroyed = one(events, sender, f"Rendering worker destroyed {self.identity} native {self.native} outstanding 0")
        joined = one(events, HOST, f"Host: Module rendering service thread joined, endpoint {self.endpoint}")
        self.retired = one(events, HOST, f"Host: Module rendering endpoint retired, endpoint {self.endpoint}")
        ordered(self.start, self.stop, self.destroyed, joined, self.retired)

    def check_link(self, events, peer, token, activated):
        require(self.token == token, f"wrong stop token {self.stop[0]}")
        self.participated = one(events, self.sender, f"Rendering worker participation {self.identity} status 0")
        ordered(self.start, self.participated, self.stop)
        if activated:
            self.active = one(events, self.sender,
                              f"Rendering worker active {self.identity} peer {peer.endpoint} token {token} POD admission 1")
            ordered(self.participated, self.active, self.stop)

    def drain(self, events, case):
        require(self.preparation != "0", f"invalid stop evidence {self.stop[0]}")
        link = f"endpoint {self.endpoint} token {self.token}"
        self.local = one(events, self.sender,
                         f"Rendering worker locally prepared {link} preparation {self.preparation} outstanding 0")
        self.prepared = one(events, COORDINATOR,
                            rf"Rendering worker prepared endpoint {self.endpoint} token {self.preparation} aggregate ([1-9]\d*) status 0")
        ordered(self.start, self.local, self.prepared, self.stop)
        if case == "late-create":
            return
        # Log writers can race after a successful FIFO write. Check each lane independently.
        for action in ("published", "consumed"):
            marker = one(events, self.sender, f"Rendering worker {action} RequestsClosed {link}")
            ordered(self.active, marker, self.local)
        if case in ("drain", "pressure", "child-first"):
            admitted = one(events, self.sender, f"Worker fixture admitted eight, ninth busy {link}")
            cancelled = 0 if case == "pressure" else 8
            settled = one(events, self.sender,
                          f"Worker fixture settled {link} results 8 failed 0 outstanding 0 cancelled {cancelled}")
            ordered(self.active, admitted, settled, self.local)


def check_child_first(events, prep, renderer):
    result = f"endpoint {renderer.endpoint} token {renderer.token} slot"
    held = one(events, RENDER, rf"Worker fixture holding admitted result {result} (\d+)")
    pending = one(events, RENDER,
                  f"Worker fixture receiver pending with held result endpoint {renderer.endpoint} preparation {renderer.preparation}")
    child = one(events, COORDINATOR, f"Worker fixture child-only prepared endpoint {prep.endpoint} token {prep.preparation}")
    delivered = one(events, RENDER, f"Worker fixture delivering held result {result} {held[1]}")
    consumed = one(events, RENDER, f"Worker fixture consumed held result {result} {held[1]}")
    ordered(held, pending, delivered, consumed, renderer.prepared)
    ordered(prep.local, child, delivered, renderer.local)


def check_independence(events, prep, renderer):
    compiled = one(events, PREP, "RenderPrep fixture pixel shader compiled")
    hold = one(events, PREP, f"Worker fixture RenderPrep hold endpoint {prep.endpoint} native {prep.native}")
    value = (int(renderer.endpoint) + 13) << 1
    progress = one(events, RENDER, f"Worker fixture Rendering completed value {value} endpoint {renderer.endpoint} native {renderer.native}")
    released = one(events, PREP, f"Worker fixture RenderPrep released endpoint {prep.endpoint}")
    ordered(prep.start, compiled, hold, progress, released, prep.active)
    ordered(renderer.start, progress, renderer.active)


def check_platform(events, pair, ready):
    provider = one(events, "platform:host", r"Worker Platform fixture ready instance ([1-9]\d*)")
    preparing = one(events, "platform:host", rf"Worker Platform fixture preparing instance {provider[1]} token [1-9]\d*")
    dependencies = set()
    for worker in pair:
        first = one(events, worker.sender, f"Worker fixture first Platform use {worker.identity}")
        acquired = one(events, worker.sender,
                       rf"Worker fixture acquired Platform endpoint {worker.endpoint} provider {provider[1]} dependency ([1-9]\d*) available 1")
        ordered(ready, first, acquired, worker.local)
        ordered(provider, acquired, worker.retired, preparing)
        dependencies.add(acquired[1])
    require(len(dependencies) == 1, "workers did not share one Platform dependency")
    return dependencies.pop()


def check_failure(events, case, instance, prep, renderer, token):
    link = case == "link-failure"
    reason = "link" if link else "Rendering"
    injected = one(events, RENDER, f"Worker fixture required {reason} unavailable endpoint {renderer.endpoint}" +
                   (f" token {token}" if link else ""))
    event = 7 if link else 0
    failed = one(events, RENDER, f"Rendering worker failure {renderer.identity} token {token} event {event} slot -1", "error")
    ordered(renderer.start, injected, failed, renderer.stop)
    if link:
        ordered(prep.participated, injected)
        ordered(renderer.active, injected)
    # Either worker can report loss first. Host may first observe the failed
    # connection result on the coordinator instead of an endpoint failure.
    endpoints = f"({renderer.endpoint}|{prep.endpoint})" if link else renderer.endpoint
    host_failures = [
        rf"Host: endpoint failure module \d+, instance {instance}, endpoint {endpoints}, stage 4",
        rf"Host: requested execution failed, module \d+, instance {instance}, endpoint {endpoints}, correlation \d+",
        rf"Host: module coordinator failed, module \d+, instance {instance}, endpoint [1-9]\d*",
    ]
    host = one(events, HOST, "(?:" + "|".join(host_failures) + ")", "error")
    ordered(injected, host)
    allowed = {failed[0], host[0]}
    if link and re.search(r"\[rendering:render_prep\].* Rendering worker failure ", events):
        peer_failure = one(events, PREP, f"Rendering worker failure {prep.identity} token {token} event 7 slot -1", "error")
        ordered(injected, peer_failure, prep.stop)
        allowed.add(peer_failure[0])
    if "Rendering coordinator failure " in events:
        coordinator = one(events, COORDINATOR,
                          rf"Rendering coordinator failure instance {instance} event \d+ correlation -?\d+", "error")
        ordered(injected, coordinator)
        allowed.add(coordinator[0])
    if "Executive module lifecycle failed" in events:
        allowed.add(one(events, HOST, "Executive module lifecycle failed, status 6", "error")[0])
    return allowed


def check_process(case, events):
    expected = 2 if case in ("startup", "platform") else 1
    negative = case in ("failure", "link-failure")
    late = case == "late-create"
    if not negative:
        one(events, "executive:executive", f"Lifecycle fixture: render-workers-{case} passed")
    count(events, "Worker fixture required ", int(negative))
    count(events, "Rendering worker started instance ", 2 * expected)
    count(events, "Rendering worker destroyed instance ", 2 * expected)
    count(events, "Rendering worker stop endpoint ", 2 * expected)
    count(events, "Host: Module rendering service thread joined,", 2 * expected)
    count(events, "Host: Module rendering endpoint retired,", 2 * expected)
    if case == "platform":
        count(events, "Worker Platform fixture ready instance ", 1)
        count(events, "Worker fixture acquired Platform endpoint ", 4)
    else:
        for marker in ("Host: Module platform execution activated", "mount platform", "Worker Platform",
                       "Worker fixture acquired Platform", "Worker fixture first Platform use"):
            count(events, marker, 0)
    if not negative:
        count(events, "Host: Module rendering execution activated", 0 if late else expected)
        count(events, "RequestsClosed", 0 if late else 4 * expected)
        count(events, "Rendering worker locally prepared endpoint ", 2 * expected)
        count(events, "Rendering worker prepared endpoint ", 2 * expected)
    if case in ("drain", "pressure", "child-first"):
        count(events, "Worker fixture admitted eight, ninth busy", 2)
        count(events, "Worker fixture settled endpoint ", 2)

    instances = re.findall(r"\[rendering:render_prep\].* Rendering worker started instance ([1-9]\d*) ", events)
    unloads = list(re.finditer(r"Module unloaded on Host worker, mount rendering$", events, re.MULTILINE))
    require(len(instances) == len(set(instances)) == len(unloads) == expected, "missing or reused Rendering instance")
    # Link loss can cancel the connection result before coordinator readiness.
    connections = events.count("Rendering workers connected instance ")
    if case == "link-failure":
        require(connections <= 1, "duplicate connection during failure")
    else:
        require(connections == (0 if late or negative else expected), "unexpected number of connected pairs")
    linked = case not in ("failure", "late-create")
    # Closing can cancel Prep's queued availability callback, but both workers
    # had to participate and consent before Rendering could close the link.
    partial = case == "link-failure" and not connections and events.count("Rendering worker active ") == 1
    if linked:
        count(events, "Rendering worker participation ", 2 * expected)
        count(events, "Rendering worker active ", 1 if partial else 2 * expected)
    else:
        count(events, "Rendering worker active ", 0)

    endpoints, tokens, dependencies = set(), set(), set()
    allowed = set()
    for index, instance in enumerate(instances):
        prep = Worker(events, PREP, instance)
        renderer = Worker(events, RENDER, instance)
        pair = (prep, renderer)
        require(prep.native != renderer.native, "workers ran on the same native thread")
        for worker in pair:
            require(worker.endpoint not in endpoints, "reused worker endpoint")
            endpoints.add(worker.endpoint)
            ordered(worker.retired, unloads[index])
            if index:
                ordered(unloads[index - 1], worker.start)
        token = renderer.token
        if linked:
            require(token != "0" and token not in tokens, "missing or reused connection token")
            tokens.add(token)
            prep.check_link(events, renderer, token, not partial)
            renderer.check_link(events, prep, token, True)
        else:
            require(token == prep.token == "0", "unexpected link at stop")
            # A pending participation request may finish with success or closing
            # after a stop request, even though the pair never connected.
            observed = 0
            for worker in pair:
                if f"Rendering worker participation {worker.identity} " in events:
                    participation = one(events, worker.sender, rf"Rendering worker participation {worker.identity} status [08]")
                    ordered(worker.start, participation, worker.destroyed)
                    observed += 1
            count(events, "Rendering worker participation ", observed)
        if connections:
            ready = one(events, COORDINATOR, rf"Rendering workers connected instance {instance} coordinator [1-9]\d* "
                        f"RenderPrep {prep.endpoint} Rendering {renderer.endpoint} token {token}")
            ordered(prep.active, ready)
            ordered(renderer.active, ready)
        if negative:
            allowed = check_failure(events, case, instance, prep, renderer, token)
            continue
        for worker in pair:
            worker.drain(events, case)
            if not late:
                ordered(ready, worker.local)
        require(prep.prepared[1] == renderer.prepared[1], "mismatched preparation aggregates")
        ordered(prep.prepared, renderer.stop)
        ordered(renderer.prepared, prep.stop)
        if case == "late-create":
            held = one(events, RENDER, f"Worker fixture holding admitted creation endpoint {renderer.endpoint}")
            release = one(events, COORDINATOR, r"Worker fixture releasing late creation during prepare token [1-9]\d*")
            returned = one(events, RENDER, f"Worker fixture returning late creation endpoint {renderer.endpoint}")
            ordered(held, release, returned, renderer.start)
        elif case == "child-first":
            check_child_first(events, prep, renderer)
        elif case == "independent":
            check_independence(events, prep, renderer)
        elif case == "platform":
            dependency = check_platform(events, pair, ready)
            require(dependency not in dependencies, "reused Platform edge on fresh activation")
            dependencies.add(dependency)
        elif case == "startup":
            one(events, RENDER, f"Vulkan connection retired token {token} owner {renderer.endpoint} "
                f"peer {prep.endpoint} generation 0 exposed grant 0")

    for diagnostic in re.findall(r"^.*\[(?:warn\w*|assert|error|critical|fatal):.*$", events, re.MULTILINE):
        require(diagnostic in allowed, f"unexpected diagnostic {diagnostic}")
