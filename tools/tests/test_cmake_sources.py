# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from cmake_sources import collect_sources


class SourceManifestTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name).resolve()
        (self.root / "source.cpp").touch()

    def project(self, body, name="project.vcxproj"):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(
            '<Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003">'
            + body + '</Project>', encoding="utf-8"
        )
        return path

    def test_shared_sources_macros_and_deduplication(self):
        shared = self.project(
            '<ItemGroup><ClCompile Include="$(MSBuildThisFileDirectory)..\\source.cpp" /></ItemGroup>',
            "vs/core.vcxitems",
        )
        project = self.project(
            '<ImportGroup Label="Shared"><Import Project="core.vcxitems" Label="Shared" /></ImportGroup>'
            '<ItemGroup><ClCompile Include="$(ProjectDir)..\\source.cpp" /></ItemGroup>',
            "vs/app.vcxproj",
        )
        sources, projects = collect_sources(project, self.root)
        self.assertEqual(sources, [self.root / "source.cpp"])
        self.assertEqual(projects, [project, shared])

    def test_header_only_shared_import_preserves_sources_and_dependencies(self):
        core = self.project(
            '<ItemGroup><ClCompile Include="$(MSBuildThisFileDirectory)..\\source.cpp" /></ItemGroup>',
            "vs/core.vcxitems",
        )
        framework = self.project(
            '<ItemGroup><ClInclude Include="$(MSBuildThisFileDirectory)..\\contract.hpp" /></ItemGroup>',
            "vs/framework.vcxitems",
        )
        (self.root / "contract.hpp").touch()
        project = self.project(
            '<ImportGroup Label="Shared"><Import Project="core.vcxitems" Label="Shared" />'
            '<Import Project="framework.vcxitems" Label="Shared" /></ImportGroup>',
            "vs/app.vcxproj",
        )
        sources, projects = collect_sources(project, self.root)
        self.assertEqual(sources, [self.root / "source.cpp"])
        self.assertEqual(projects, [project, core, framework])

    def test_compiled_framework_shared_import_is_included_once(self):
        core = self.project(
            '<ItemGroup><ClCompile Include="$(MSBuildThisFileDirectory)..\\source.cpp" /></ItemGroup>',
            "vs/core.vcxitems",
        )
        (self.root / "participation.cpp").touch()
        framework = self.project(
            '<ItemGroup><ClCompile Include="$(MSBuildThisFileDirectory)..\\participation.cpp" /></ItemGroup>',
            "vs/framework.vcxitems",
        )
        project = self.project(
            '<ImportGroup Label="Shared"><Import Project="core.vcxitems" Label="Shared" />'
            '<Import Project="framework.vcxitems" Label="Shared" />'
            '<Import Project="framework.vcxitems" Label="Shared" /></ImportGroup>',
            "vs/app.vcxproj",
        )
        sources, projects = collect_sources(project, self.root)
        self.assertEqual(sources, [self.root / "source.cpp", self.root / "participation.cpp"])
        self.assertEqual(projects, [project, core, framework])

    def test_unsupported_source_selection_fails(self):
        cases = [
            '<ItemGroup Condition="false"><ClCompile Include="source.cpp" /></ItemGroup>',
            '<ItemGroup><ClCompile Include="source.cpp" Condition="false" /></ItemGroup>',
            '<ItemGroup><ClCompile Include="source.cpp"><ExcludedFromBuild>true</ExcludedFromBuild></ClCompile></ItemGroup>',
            '<ItemGroup><ClCompile Remove="source.cpp" /></ItemGroup>',
            '<ItemGroup><ClCompile Include="*.cpp" /></ItemGroup>',
            '<ItemGroup><ClCompile Include="$(Unknown)source.cpp" /></ItemGroup>',
            '<ItemGroup><ClCompile Include="missing.cpp" /></ItemGroup>',
            '<ItemGroup><ClCompile Include="../outside.cpp" /></ItemGroup>',
            '<Import Project="custom.props" />',
        ]
        for body in cases:
            with self.subTest(body=body), self.assertRaises(ValueError):
                collect_sources(self.project(body), self.root)

    def check_settings_import(self, name):
        settings = self.project(
            '<ItemDefinitionGroup><ClCompile><ExceptionHandling>false</ExceptionHandling>'
            '<PreprocessorDefinitions>_HAS_EXCEPTIONS=0;%(PreprocessorDefinitions)</PreprocessorDefinitions>'
            '</ClCompile></ItemDefinitionGroup>', 'vs/' + name)
        body = (f'<Import Project="{name}" />'
                '<ItemGroup><ClCompile Include="..\\source.cpp" /></ItemGroup>')
        project = self.project(body, 'vs/app.vcxproj')
        sources, projects = collect_sources(project, self.root)
        self.assertEqual(sources, [self.root / 'source.cpp'])
        self.assertEqual(projects, [project, settings])
        with self.assertRaisesRegex(ValueError, 'conditional build settings'):
            collect_sources(self.project(body.replace('<Import ', '<Import Condition="false" '),
                                         'vs/app.vcxproj'), self.root)
        self.project(body, 'vs/app.vcxproj')
        self.project('<ItemGroup><ClCompile Include="missing.cpp" /></ItemGroup>',
                     'vs/' + name)
        with self.assertRaisesRegex(ValueError, 'missing file'):
            collect_sources(project, self.root)

    def test_engine_settings_import_is_tracked_and_checked(self):
        self.check_settings_import('MorphicEngineSettings.props')

    def test_basis_settings_import_is_tracked_and_checked(self):
        self.check_settings_import('BasisUniversalSettings.props')

    def test_conditional_shared_import_fails(self):
        self.project('<ItemGroup><ClCompile Include="source.cpp" /></ItemGroup>', "core.vcxitems")
        project = self.project(
            '<ImportGroup Condition="false"><Import Project="core.vcxitems" Label="Shared" /></ImportGroup>'
        )
        with self.assertRaisesRegex(ValueError, "conditional shared import"):
            collect_sources(project, self.root)

    def test_reviewed_dxc_boundary_metadata(self):
        source = self.root / "rendering/runtime/shader/shader_compiler.cpp"
        source.parent.mkdir(parents=True)
        source.touch()
        body = (
            '<ItemGroup><ClCompile Include="..\\rendering\\runtime\\shader\\shader_compiler.cpp">'
            '<AdditionalIncludeDirectories>$(ProjectDir)..\\build\\dependencies\\dxc\\inc;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>'
            '</ClCompile></ItemGroup>'
        )
        for name in ("MorphicRendering", "MorphicRenderingWorkersFixture", "MorphicTests"):
            path = f"visual_studio/{name}.vcxproj"
            self.assertEqual(collect_sources(self.project(body, path), self.root)[0], [source])
            for changed in (
                body.replace("dxc\\inc", "dxc\\other"),
                body.replace("shader_compiler.cpp", "other.cpp"),
                body.replace("<AdditionalIncludeDirectories>", '<AdditionalIncludeDirectories Condition="false">'),
                body.replace("</ClCompile>", "<ExceptionHandling>Sync</ExceptionHandling></ClCompile>"),
                body.replace("</ClCompile>", "<ExcludedFromBuild>true</ExcludedFromBuild></ClCompile>"),
            ):
                with self.subTest(project=name, body=changed), self.assertRaisesRegex(ValueError, "per-file ClCompile"):
                    collect_sources(self.project(changed, path), self.root)
        with self.assertRaisesRegex(ValueError, "per-file ClCompile"):
            collect_sources(self.project(body, "visual_studio/MorphicLifecycleFixture.vcxproj"), self.root)

    def test_reflection_exception_metadata_is_rejected(self):
        source = self.root / "rendering/runtime/shader/spirv_reflect_adapter.cpp"
        source.parent.mkdir(parents=True)
        source.touch()
        body = (
            '<ItemGroup><ClCompile Include="..\\rendering\\runtime\\shader\\spirv_reflect_adapter.cpp">'
            '<ExceptionHandling>false</ExceptionHandling>'
            '<AdditionalOptions>/EHs /EHc- %(AdditionalOptions)</AdditionalOptions>'
            '</ClCompile></ItemGroup>'
        )
        for name in ("MorphicRendering", "MorphicTests"):
            with self.assertRaisesRegex(ValueError, "per-file ClCompile"):
                collect_sources(self.project(body, f"visual_studio/{name}.vcxproj"), self.root)

    def test_shared_import_cycle_fails(self):
        project = self.project('<Import Project="core.vcxitems" Label="Shared" />')
        self.project('<Import Project="project.vcxproj" Label="Shared" />', "core.vcxitems")
        with self.assertRaisesRegex(ValueError, "Cyclic"):
            collect_sources(project, self.root)

    def test_empty_project_fails(self):
        with self.assertRaisesRegex(ValueError, r"no C\+\+ sources"):
            collect_sources(self.project(""), self.root)


if __name__ == "__main__":
    unittest.main()
