// log.cpp - CSV olay kaydı.
#include "log.h"

#include <stdio.h>

namespace ndnmesh {

void CsvLog::faceToText(FaceId face, char out[4]) {
  if (face == kFaceApp) {
    out[0] = 'A'; out[1] = 'P'; out[2] = 'P'; out[3] = '\0';
  } else if (face == kFaceNone) {
    out[0] = '-'; out[1] = '\0';
  } else {
    out[0] = static_cast<char>(face);  // 'A'..'Z' ya da '*'
    out[1] = '\0';
  }
}

void CsvLog::onEvent(const Event& ev) {
  char uri[kNameMaxLen + 32];
  if (ev.name != nullptr) {
    ev.name->toUri(uri, sizeof(uri));
  } else {
    uri[0] = '-';
    uri[1] = '\0';
  }
  char face[4];
  faceToText(ev.face, face);
  snprintf(line_, sizeof(line_), "%lu,%c,%s,%c,%s,%08lx,%s,%ld,%s",
           static_cast<unsigned long>(platform_.nowMs()), node_, ev.kind, ev.pkt, uri,
           static_cast<unsigned long>(ev.nonce), face, static_cast<long>(ev.value), ev.info ? ev.info : "");
  out_.writeLine(line_);
}

void CsvLog::comment(const char* text) {
  snprintf(line_, sizeof(line_), "# %c %s", node_, text);
  out_.writeLine(line_);
}

}  // namespace ndnmesh
