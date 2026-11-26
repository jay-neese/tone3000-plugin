#include "ChatAccount.h"
#if JUCE_WINDOWS
#include <windows.h>
#include <wincred.h>
#pragma comment(lib, "Advapi32.lib")
#endif
namespace t3k::ui {
juce::String readChatKey() {
#if JUCE_WINDOWS && !defined(T3K_TESTBED_FIXTURES)
  PCREDENTIALW credential = nullptr;
  if (CredReadW(L"TONE3000/OpenAI", CRED_TYPE_GENERIC, 0, &credential)) {
    auto key = juce::String::fromUTF8(reinterpret_cast<const char*>(credential->CredentialBlob),
                                      static_cast<int>(credential->CredentialBlobSize));
    CredFree(credential);
    return key;
  }
#endif
  return {};
}
bool saveChatKey(const juce::String& key) {
#if JUCE_WINDOWS && !defined(T3K_TESTBED_FIXTURES)
  CREDENTIALW credential{};
  credential.Type = CRED_TYPE_GENERIC;
  credential.TargetName = const_cast<wchar_t*>(L"TONE3000/OpenAI");
  credential.UserName = const_cast<wchar_t*>(L"OpenAI API key");
  credential.Persist = CRED_PERSIST_LOCAL_MACHINE;
  credential.CredentialBlobSize = static_cast<DWORD>(key.getNumBytesAsUTF8());
  credential.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char*>(key.toRawUTF8()));
  return CredWriteW(&credential, 0) != FALSE;
#else
  juce::ignoreUnused(key);
  return false;
#endif
}
bool deleteChatKey() {
#if JUCE_WINDOWS && !defined(T3K_TESTBED_FIXTURES)
  return CredDeleteW(L"TONE3000/OpenAI", CRED_TYPE_GENERIC, 0) || GetLastError() == ERROR_NOT_FOUND;
#else
  return false;
#endif
}
}  // namespace t3k::ui
