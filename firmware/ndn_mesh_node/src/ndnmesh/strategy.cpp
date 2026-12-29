// strategy.cpp - Taşkın ve kendi kendine öğrenme stratejileri.
#include "strategy.h"

#include "forwarder.h"

namespace ndnmesh {

void FloodingStrategy::afterReceiveInterest(Forwarder& fw, const Interest& interest, FaceId inFace,
                                            PitEntry& entry) {
  entry.forwardedViaFib = false;
  fw.sendInterest(entry, interest, kFaceBroadcast, inFace);
}

void SelfLearningStrategy::afterReceiveInterest(Forwarder& fw, const Interest& interest, FaceId inFace,
                                                PitEntry& entry) {
  FibEntry* route = fw.fib().longestPrefixMatch(interest.name);
  if (route != nullptr && route->learned && isNeighborFace(route->nextHop) && route->nextHop != inFace) {
    entry.forwardedViaFib = true;
    entry.fibNextHop = route->nextHop;
    fw.sendInterest(entry, interest, route->nextHop, inFace);
    return;
  }
  entry.forwardedViaFib = false;  // yol bilinmiyor: taşkın
  fw.sendInterest(entry, interest, kFaceBroadcast, inFace);
}

void SelfLearningStrategy::beforeSatisfyInterest(Forwarder& fw, const Data& data, FaceId inFace,
                                                 PitEntry& entry) {
  (void)entry;
  if (!isNeighborFace(inFace)) return;  // yerel üreticiden gelen Data'dan öğrenilecek bir şey yok
  Name prefix = data.name.prefix(kLearnPrefixComps);
  if (fw.fib().upsert(prefix, inFace, true, fw.now()) == 1) {
    fw.emit("FIB_ADD", '-', &prefix, 0, inFace, static_cast<int32_t>(fw.fib().used()), "ogrenildi");
  }
}

void SelfLearningStrategy::onInterestTimeout(Forwarder& fw, PitEntry& entry) {
  if (!entry.forwardedViaFib) return;
  Name prefix = entry.name.prefix(kLearnPrefixComps);
  FibEntry* route = fw.fib().longestPrefixMatch(entry.name);
  // Yol, bu Interest gönderildikten sonra bir Data ile yeniden doğrulandıysa silme:
  // eski bir zaman aşımı yeni öğrenilmiş yolu bozmasın.
  if (route != nullptr && route->learned && route->nextHop == entry.fibNextHop && route->prefix.equals(prefix) &&
      timeReached(entry.createdMs, route->updatedMs)) {
    fw.fib().remove(prefix);
    fw.emit("FIB_DEL", '-', &prefix, 0, entry.fibNextHop, static_cast<int32_t>(fw.fib().used()),
            "zaman_asimi");
  }
}

}  // namespace ndnmesh
