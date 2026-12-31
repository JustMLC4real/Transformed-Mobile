"""Makes a project for Xcode, build_ios/xcode/TransformedMobile.xcodeproj, which signs the app that build_app_ios.py put
together and puts it on a device by cable. It compiles nothing itself. The chosen team is kept in it, so it isn't in git.

usage: python3 scripts/ios/xcode_project.py [--team <its number>]     (else the team is chosen in Xcode)
"""
import argparse
import os
import pathlib
import sys

os.environ['SASRT_PLATFORM'] = 'ios'

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import IOS_VERSION, write_text  # noqa: E402  (it tells where the rest is)
from build_app_ios import APP, PORT  # noqa: E402

PROJECT = PORT / 'build_ios/xcode/TransformedMobile.xcodeproj'
IDENTIFIER = 'nl.sasrt.test'  # not the app's real one, which would then belong to whichever team tests with it

# The app's program and what goes with it take the place of what Xcode made, and are signed as it signs the app.
# (The program is told to be what the script makes, or Xcode would not sign it again the next time.)
SCRIPT = f'''set -e
from="{APP}"
to="$TARGET_BUILD_DIR/$WRAPPER_NAME"
rsync -a --exclude Info.plist "$from/" "$to/"
rsync -a --delete "$from/shaders" "$from/Frameworks" "$to/"
[ -n "$EXPANDED_CODE_SIGN_IDENTITY" ] || exit 0
for part in "$to"/Frameworks/*; do
  codesign --force --sign "$EXPANDED_CODE_SIGN_IDENTITY" --timestamp=none "$part"
done
'''


def quoted(text):
    return '"' + text.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n') + '"'


def settings(**values):
    return ' '.join(f'{name} = {quoted(value)};' for name, value in values.items())


def project(team):
    of_project = settings(SDKROOT='iphoneos', IPHONEOS_DEPLOYMENT_TARGET=IOS_VERSION, ARCHS='arm64', ONLY_ACTIVE_ARCH='YES',
                          ALWAYS_SEARCH_USER_PATHS='NO')
    of_target = settings(PRODUCT_NAME='TransformedMobile', PRODUCT_BUNDLE_IDENTIFIER=IDENTIFIER,
                         INFOPLIST_FILE=str(PORT / 'ios/Info.plist'), TARGETED_DEVICE_FAMILY='1,2',
                         CODE_SIGN_STYLE='Automatic', DEVELOPMENT_TEAM=team, ENABLE_USER_SCRIPT_SANDBOXING='NO',
                         ENABLE_DEBUG_DYLIB='NO')
    return f'''// !$*UTF8*$!
{{
	archiveVersion = 1;
	classes = {{}};
	objectVersion = 56;
	objects = {{
		A00000000000000000000001 = {{isa = PBXProject; attributes = {{LastUpgradeCheck = 2650;}}; buildConfigurationList = A00000000000000000000002; compatibilityVersion = "Xcode 14.0"; developmentRegion = en; hasScannedForEncodings = 0; knownRegions = (en, Base); mainGroup = A00000000000000000000003; productRefGroup = A00000000000000000000004; projectDirPath = ""; projectRoot = ""; targets = (A00000000000000000000005);}};
		A00000000000000000000002 = {{isa = XCConfigurationList; buildConfigurations = (A00000000000000000000006); defaultConfigurationIsVisible = 0; defaultConfigurationName = Debug;}};
		A00000000000000000000003 = {{isa = PBXGroup; children = (A00000000000000000000004); sourceTree = "<group>";}};
		A00000000000000000000004 = {{isa = PBXGroup; children = (A00000000000000000000007); name = Products; sourceTree = "<group>";}};
		A00000000000000000000005 = {{isa = PBXNativeTarget; buildConfigurationList = A00000000000000000000008; buildPhases = (A00000000000000000000009); buildRules = (); dependencies = (); name = TransformedMobile; productName = TransformedMobile; productReference = A00000000000000000000007; productType = "com.apple.product-type.application";}};
		A00000000000000000000006 = {{isa = XCBuildConfiguration; buildSettings = {{{of_project}}}; name = Debug;}};
		A00000000000000000000007 = {{isa = PBXFileReference; explicitFileType = wrapper.application; includeInIndex = 0; path = TransformedMobile.app; sourceTree = BUILT_PRODUCTS_DIR;}};
		A00000000000000000000008 = {{isa = XCConfigurationList; buildConfigurations = (A0000000000000000000000A); defaultConfigurationIsVisible = 0; defaultConfigurationName = Debug;}};
		A00000000000000000000009 = {{isa = PBXShellScriptBuildPhase; alwaysOutOfDate = 1; buildActionMask = 2147483647; files = (); inputPaths = (); outputPaths = ("$(TARGET_BUILD_DIR)/$(EXECUTABLE_PATH)"); name = "Put the app in"; runOnlyForDeploymentPostprocessing = 0; shellPath = /bin/sh; shellScript = {quoted(SCRIPT)};}};
		A0000000000000000000000A = {{isa = XCBuildConfiguration; buildSettings = {{{of_target}}}; name = Debug;}};
	}};
	rootObject = A00000000000000000000001;
}}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--team', default='')
    PROJECT.mkdir(parents=True, exist_ok=True)
    write_text(PROJECT / 'project.pbxproj', project(parser.parse_args().team))
    print(PROJECT)


if __name__ == '__main__':
    main()
