#ifndef SP_CEXT_ENCODING_H
#define SP_CEXT_ENCODING_H
#include <strings.h>
#include <ruby/encoding.h>

/* The encodings a String of the program can carry, with CRuby's indexes:
 * ASCII-8BIT or UTF-8 (sp_String.binary); US-ASCII is an encoding no String
 * answers with, so a test for it is false. The UTF-16 pair exists only so
 * that rb_enc_find_index names them: no String has either. */
struct sp_cext_encoding { int binary; int index; const char *name; };
static struct sp_cext_encoding ascii8bit={1,0,"ASCII-8BIT"}, utf8={0,1,"UTF-8"}, usascii={0,2,"US-ASCII"},
    utf16le={0,100,"UTF-16LE"}, utf16be={0,101,"UTF-16BE"};
static rb_encoding *const encodings[]={&ascii8bit,&utf8,&usascii,&utf16le,&utf16be,NULL};
rb_encoding *rb_ascii8bit_encoding(void) { return &ascii8bit; }
rb_encoding *rb_utf8_encoding(void) { return &utf8; }
rb_encoding *rb_usascii_encoding(void) { return &usascii; }
int rb_ascii8bit_encindex(void) { return ascii8bit.index; }
int rb_utf8_encindex(void) { return utf8.index; }
int rb_usascii_encindex(void) { return usascii.index; }
int rb_enc_to_index(rb_encoding *encoding) { return encoding ? encoding->index : -1; }
rb_encoding *rb_enc_from_index(int index) {
    for(int i=0;encodings[i];i++)if(encodings[i]->index==index)return encodings[i];
    return NULL;
}
int rb_enc_find_index(const char *name) {
    for(int i=0;encodings[i];i++)if(!strcasecmp(encodings[i]->name,name))return encodings[i]->index;
    if(!strcasecmp(name,"BINARY"))return ascii8bit.index;
    return -1;
}
#endif
