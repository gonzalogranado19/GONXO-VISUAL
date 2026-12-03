"""Genera GonxoVisual.vcxproj y .filters a partir de las carpetas src/ y de ofxImGui.

Uso: python tools/generar_vcxproj.py
Ejecútalo después de añadir o quitar archivos .cpp/.h en src/.
"""
import os
import uuid
from xml.sax.saxutils import escape

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAME = 'GonxoVisual'
GUID = '{6A0F3C52-7D1B-4E2A-9B5C-5F0D2C7E9A11}'
OFLIB_GUID = '{5837595d-aca9-485c-8e76-729040ce4b0b}'

IMGUI_SRC = [
    'src/BaseEngine.cpp', 'src/DefaultTheme.cpp', 'src/EngineGLFW.cpp', 'src/EngineOpenFrameworks.cpp',
    'src/EngineOpenGLES.cpp', 'src/Gui.cpp', 'src/GuiDebugWindow.cpp', 'src/GuiEventHelper.cpp',
    'src/ImCanvas.cpp', 'src/ImHelpers.cpp', 'src/ImViewport.cpp', 'src/ofxImGuiLoggerChannel.cpp',
    'libs/imgui/backends/imgui_impl_glfw.cpp', 'libs/imgui/backends/imgui_impl_glfw_context_support.cpp',
    'libs/imgui/backends/imgui_impl_opengl2.cpp', 'libs/imgui/backends/imgui_impl_opengl3.cpp',
    'libs/imgui/extras/imgui_stdlib.cpp', 'libs/imgui/src/imgui.cpp', 'libs/imgui/src/imgui_demo.cpp',
    'libs/imgui/src/imgui_draw.cpp', 'libs/imgui/src/imgui_tables.cpp', 'libs/imgui/src/imgui_widgets.cpp',
]
IMGUI_INC = ['src', 'libs/imgui', 'libs/imgui/src', 'libs/imgui/backends', 'libs/imgui/extras']
DEFINES = ['ofxAddons_ENABLE_IMGUI']


def win(p):
    return p.replace('/', '\\')


app_cpp, app_h = [], []
for d, dirs, files in os.walk(os.path.join(ROOT, 'src')):
    dirs.sort()
    for f in sorted(files):
        rel = win(os.path.relpath(os.path.join(d, f), ROOT))
        if f.endswith(('.cpp', '.c')):
            app_cpp.append(rel)
        elif f.endswith(('.h', '.hpp', '.inl')):
            app_h.append(rel)

imgui_cpp = ['$(GV_OF)addons\\ofxImGui\\' + win(s) for s in IMGUI_SRC]
includes = ['$(ProjectDir)src'] + ['$(GV_OF)addons\\ofxImGui\\' + win(i) for i in IMGUI_INC]
inc = ';'.join(includes) + ';%(AdditionalIncludeDirectories)'
defs = ';'.join(DEFINES) + ';%(PreprocessorDefinitions)'


def config(cfg):
    debug = cfg == 'Debug'
    return f'''  <ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='{cfg}|x64'">
    <ClCompile>
      <Optimization>{'Disabled' if debug else 'MaxSpeed'}</Optimization>
      <PreprocessorDefinitions>{escape(defs)}</PreprocessorDefinitions>
      <RuntimeLibrary>{'MultiThreadedDebugDLL' if debug else 'MultiThreadedDLL'}</RuntimeLibrary>
      <WarningLevel>Level3</WarningLevel>
      <AdditionalIncludeDirectories>{escape(inc)}</AdditionalIncludeDirectories>
      <CompileAs>CompileAsCpp</CompileAs>
      <MultiProcessorCompilation>true</MultiProcessorCompilation>
      <ObjectFileName>$(IntDir)%(Filename).obj</ObjectFileName>
      <LanguageStandard>stdcpp17</LanguageStandard>
      <AdditionalOptions>/Zc:__cplusplus /utf-8 /bigobj %(AdditionalOptions)</AdditionalOptions>
      <DebugInformationFormat>ProgramDatabase</DebugInformationFormat>
    </ClCompile>
    <Link>
      <GenerateDebugInformation>true</GenerateDebugInformation>
      <SubSystem>Console</SubSystem>
      <RandomizedBaseAddress>true</RandomizedBaseAddress>{'' if debug else '''
      <OptimizeReferences>true</OptimizeReferences>
      <EnableCOMDATFolding>true</EnableCOMDATFolding>'''}
    </Link>
    <PostBuildEvent>
      <Command>if exist "$(ProjectDir)dll\\x64\\*.dll" xcopy /Y /E "$(ProjectDir)dll\\x64\\*.dll" "$(TargetDir)"</Command>
    </PostBuildEvent>
  </ItemDefinitionGroup>
'''


cl = '\n'.join(f'    <ClCompile Include="{escape(s)}" />' for s in app_cpp + imgui_cpp)
hd = '\n'.join(f'    <ClInclude Include="{escape(h)}" />' for h in app_h)

proj = f'''<?xml version="1.0" encoding="utf-8"?>
<!-- Generado por tools/generar_vcxproj.py: no editar a mano la lista de archivos. -->
<Project DefaultTargets="Build" ToolsVersion="17.0" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <ItemGroup Label="ProjectConfigurations">
    <ProjectConfiguration Include="Debug|x64">
      <Configuration>Debug</Configuration>
      <Platform>x64</Platform>
    </ProjectConfiguration>
    <ProjectConfiguration Include="Release|x64">
      <Configuration>Release</Configuration>
      <Platform>x64</Platform>
    </ProjectConfiguration>
  </ItemGroup>
  <PropertyGroup Label="Globals">
    <ProjectGuid>{GUID}</ProjectGuid>
    <Keyword>Win32Proj</Keyword>
    <RootNamespace>{NAME}</RootNamespace>
    <WindowsTargetPlatformVersion>10.0</WindowsTargetPlatformVersion>
  </PropertyGroup>
  <!-- openFrameworks 0.12.1 se descarga en external\\openFrameworks con scripts\\setup.ps1 -->
  <PropertyGroup Label="UserMacros">
    <GV_OF Condition="'$(GV_OF)'==''">$(MSBuildThisFileDirectory)external\\openFrameworks\\</GV_OF>
  </PropertyGroup>
  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.Default.props" />
  <PropertyGroup Condition="'$(Configuration)'=='Debug'" Label="Configuration">
    <ConfigurationType>Application</ConfigurationType>
    <CharacterSet>Unicode</CharacterSet>
    <PlatformToolset>v143</PlatformToolset>
  </PropertyGroup>
  <PropertyGroup Condition="'$(Configuration)'=='Release'" Label="Configuration">
    <ConfigurationType>Application</ConfigurationType>
    <CharacterSet>Unicode</CharacterSet>
    <WholeProgramOptimization>false</WholeProgramOptimization>
    <PlatformToolset>v143</PlatformToolset>
  </PropertyGroup>
  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.props" />
  <ImportGroup Condition="'$(Configuration)'=='Release'" Label="PropertySheets">
    <Import Project="$(GV_OF)libs\\openFrameworksCompiled\\project\\vs\\openFrameworksRelease.props" />
  </ImportGroup>
  <ImportGroup Condition="'$(Configuration)'=='Debug'" Label="PropertySheets">
    <Import Project="$(GV_OF)libs\\openFrameworksCompiled\\project\\vs\\openFrameworksDebug.props" />
  </ImportGroup>
  <PropertyGroup>
    <OutDir>$(ProjectDir)bin\\</OutDir>
    <IntDir>$(ProjectDir)obj\\$(Platform)\\$(Configuration)\\</IntDir>
    <TargetName Condition="'$(Configuration)'=='Debug'">$(ProjectName)_debug</TargetName>
    <LinkIncremental Condition="'$(Configuration)'=='Debug'">true</LinkIncremental>
    <LinkIncremental Condition="'$(Configuration)'=='Release'">false</LinkIncremental>
  </PropertyGroup>
{config('Debug')}{config('Release')}  <ItemGroup>
{cl}
  </ItemGroup>
  <ItemGroup>
{hd}
  </ItemGroup>
  <ItemGroup>
    <ProjectReference Include="$(GV_OF)libs\\openFrameworksCompiled\\project\\vs\\openframeworksLib.vcxproj">
      <Project>{OFLIB_GUID}</Project>
    </ProjectReference>
  </ItemGroup>
  <ItemGroup>
    <ResourceCompile Include="icon.rc">
      <AdditionalOptions Condition="'$(Configuration)'=='Debug'">/D_DEBUG %(AdditionalOptions)</AdditionalOptions>
      <AdditionalIncludeDirectories>$(GV_OF)libs\\openFrameworksCompiled\\project\\vs</AdditionalIncludeDirectories>
    </ResourceCompile>
  </ItemGroup>
  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.targets" />
</Project>
'''
open(os.path.join(ROOT, NAME + '.vcxproj'), 'w', encoding='utf-8', newline='\r\n').write(proj)

# Filtros (carpetas en el Explorador de soluciones)
filters = set()


def filt(path):
    p = path.replace('$(GV_OF)addons\\', 'addons\\')
    d = os.path.dirname(p.replace('\\', '/')).replace('/', '\\')
    parts = d.split('\\') if d else []
    for k in range(1, len(parts) + 1):
        filters.add('\\'.join(parts[:k]))
    return d


ic = [(s, filt(s)) for s in app_cpp + imgui_cpp]
ih = [(h, filt(h)) for h in app_h]
out = ['<?xml version="1.0" encoding="utf-8"?>',
       '<Project ToolsVersion="4.0" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">', '  <ItemGroup>']
for f in sorted(filters):
    out.append(f'    <Filter Include="{escape(f)}">\n      <UniqueIdentifier>{{{str(uuid.uuid5(uuid.NAMESPACE_URL, f)).upper()}}}</UniqueIdentifier>\n    </Filter>')
out.append('  </ItemGroup>\n  <ItemGroup>')
for s, f in ic:
    out.append(f'    <ClCompile Include="{escape(s)}">\n      <Filter>{escape(f)}</Filter>\n    </ClCompile>')
out.append('  </ItemGroup>\n  <ItemGroup>')
for h, f in ih:
    out.append(f'    <ClInclude Include="{escape(h)}">\n      <Filter>{escape(f)}</Filter>\n    </ClInclude>')
out.append('  </ItemGroup>\n  <ItemGroup>\n    <ResourceCompile Include="icon.rc" />\n  </ItemGroup>\n</Project>\n')
open(os.path.join(ROOT, NAME + '.vcxproj.filters'), 'w', encoding='utf-8', newline='\r\n').write('\n'.join(out))
print('OK:', len(app_cpp), 'cpp propios,', len(imgui_cpp), 'cpp de ofxImGui,', len(app_h), 'cabeceras')
