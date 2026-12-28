#ifndef MICRORENDERING_PROBE_LOOKUP_GLSL
#define MICRORENDERING_PROBE_LOOKUP_GLSL

uint findProbe(ivec3 gridPos) {
  // The probe hash table has a power-of-two entry count.
  const uint h = probeGridPosHash(gridPos) & (uint(hashTable.length()) - 1u);
  uint id = hashTable[h];
  for(int i = 0; i < 8 && id != NULL && id <= numProbes && id < probes.length(); ++i) {
    if(probes[id].pos == gridPos)
      return id;
    id = probes[id].pNext;
    }
  return NULL;
  }

#endif
