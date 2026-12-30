#undef NDEBUG
#define UNICODE
#define _UNICODE
#include "windows_bridge_input.h"
#define main checkDefense
#include "testcase.cpp"
#undef main
int main(){
  checkDefense();
  BridgeShared ipc{};
  BackgroundInput input;
  input.shared_=&ipc;
  assert(!input.pulseKey('2'));
  ipc.run=1;ipc.hookReady=1;ipc.target=55;ipc.status=2;
  assert(input.attachedTo(55)&&!input.attachedTo(56));
  assert(input.pulseKey('2') && ipc.interactVk==50 && input.keyPending());
  assert(!input.pulseKey('3') && ipc.interactVk==50);
  ipc.interactApplied=ipc.interactPulse;
  assert(!input.keyPending());
  assert(input.pulseKey('3') && ipc.interactVk==51 && ipc.interactPulse==2);
  input.shared_=nullptr;
  std::cout<<"PASS bridge key codes, pending guard and acknowledgement\n";
}


