// log.h - Zaman damgalı CSV olay kaydı (G8).
//
// Her olay seri porta tek satır olarak yazılır:
//   t_ms,node,ev,pkt,name,nonce,face,val,info
//   1532,D,TX,I,/mesh/A/temp/7,5f2a91c3,B,27,
// '#' ile başlayan satırlar açıklamadır; tools/analiz.py bunları atlar.
#pragma once

#include "interfaces.h"

namespace ndnmesh {

class CsvLog : public EventSink {
 public:
  CsvLog(Platform& platform, LineWriter& out) : platform_(platform), out_(out) {}
  void setNode(char id) { node_ = id; }
  void onEvent(const Event& ev) override;
  void comment(const char* text);
  static const char* header() { return "t_ms,node,ev,pkt,name,nonce,face,val,info"; }
  static void faceToText(FaceId face, char out[4]);

 private:
  Platform& platform_;
  LineWriter& out_;
  char node_ = '?';
  char line_[256] = {};  // en uzun satır STATS: en kötü durumda ~230 karakter
};

}  // namespace ndnmesh
