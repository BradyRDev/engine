#ifndef FONT_SEQUENCE_CONTEXT_TABLE_H_
#define FONT_SEQUENCE_CONTEXT_TABLE_H_

#include <core/types.h>

namespace Font {

    struct SequenceLookupRecord {
        u16 sequenceIndex = 0;
        u16 lookupListIndex = 0;
    };

}


#endif