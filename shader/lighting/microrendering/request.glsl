bool reuseProbe(ivec3 gridPos, const uint h) {
  uint probeId = hashTable[h % hashTable.length()];
  for(int i=0; i<8; ++i) {
    if(probeId==0)
      break;
    probe p = probes[probeId];
    if(p.pos == gridPos) {
      atomicOr(reuseBit[probeId / 32u], 1u << (probeId % 32u));
      return true;
      }
    probeId = p.pNext;
    }
  return false;
  }

void processProbe(ivec3 gridPos, uint threadId, int lod, uint dirID) {
  const uint h = probeGridPosHash(gridPos);

  if(reuseProbe(gridPos, h))
    return;

  const uint value    = packRequest(threadId, dirID, lod);
  const uint voteHash = pcg3d(uvec3(gridPos)).x;
  const uint bucket   = voteHash % uint(voteTable.length());
  atomicMax(voteTable[bucket], value);
  }
