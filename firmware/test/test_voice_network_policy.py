"""Compile the actual activity radio policy against lightweight host activity stubs."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

class VoiceNetworkPolicyTest(unittest.TestCase):
    def test_local_screens_allow_queued_delivery(self):
        compiler = shutil.which("clang++") or shutil.which("c++")
        if not compiler:
            self.skipTest("A host C++ compiler is required")
        root = Path(__file__).parents[1]
        source = (root / 'src/activities/ActivityManager.cpp').read_text()
        start = source.index('bool ActivityManager::voiceNetworkAllowed(')
        end = source.index('\n}', start) + 2
        actual = source[start:end]
        harness = r'''
#include <cassert>
#include <cstdio>
#include <string>
#include <initializer_list>
struct Activity {
  std::string name;
  bool reader=false, home=false;
  bool isReaderActivity() const {return reader;}
  bool isHomeActivity() const {return home;}
};
struct ActivityManager {static bool voiceNetworkAllowed(const Activity*);};
'''+actual+r'''
int main() {
 assert(!ActivityManager::voiceNetworkAllowed(nullptr));
 for(const char* name : {"Library","FileBrowser","MindOSVoice","MindOSNotes"}) {
   Activity screen{name}; assert(ActivityManager::voiceNetworkAllowed(&screen));
 }
 for(const char* name : {"WifiSelection","CrossPointWebServer","UsbDrive","CalibreConnect",
                         "OtaUpdate","FontDownload","ClockSync","OpdsBookBrowser","PluginCatalog"}) {
   Activity screen{name}; assert(!ActivityManager::voiceNetworkAllowed(&screen));
 }
 Activity reader{"Reader",true,false}, home{"Home",false,true};
 assert(ActivityManager::voiceNetworkAllowed(&reader));
 assert(ActivityManager::voiceNetworkAllowed(&home));
 std::puts("Local library/files release radio; foreground network screens stay exclusive");
}
'''
        with tempfile.TemporaryDirectory() as temp:
            src = Path(temp) / 'policy.cpp'
            binary = Path(temp) / 'policy'
            src.write_text(harness)
            subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror',
                            '-fsanitize=address,undefined',str(src),'-o',str(binary)],check=True)
            subprocess.run([str(binary)],check=True)

if __name__ == '__main__':
    unittest.main()
