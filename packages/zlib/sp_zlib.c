/* sp_zlib.c -- DEFLATE (RFC 1951), zlib (RFC 1950) and gzip (RFC 1952) for
   the `zlib` spin package (Path B carried C), linked on demand when
   `require "zlib"` appears.

   WHY THIS IS NOT A BINDING TO THE SYSTEM libz. packages/openssl is glue over
   the system libssl on purpose: TLS has trust anchors and a protocol clock,
   and both belong to the distribution. Decompression has neither. What it has
   instead is a host problem: a machine with libz.so.1 and no zlib.h -- an
   ordinary developer box without the -dev package, which is where this was
   written -- would fail the availability probe, drop the package, and give a
   green `make test` that never ran a line of it. That is the exact failure
   the openssl probe's comment is about. spinel already carries its own regexp
   engine and bigint rather than depending on the host's; this is the same
   answer for the same reason.

   Inflate is complete: stored, fixed-Huffman and dynamic-Huffman blocks, with
   the zlib and gzip wrappers and their checksums. Deflate is zlib's own
   algorithm (credited where it starts, below): it writes the bytes libz
   writes, in one call or in pieces.
   Both work on a stream in pieces. Deflate keeps its encoder here, in a
   GC object Zlib::Deflate holds (deflate in pieces, below), and the Ruby
   side writes the wrapper and keeps the checksum. Inflate keeps no state
   here: it reads as far as the input it is given goes and says where it
   stopped, and the Ruby side keeps the input still to read and the window.

   Binary safe throughout: input length comes from the string header
   (sp_str_byte_len), output is a length-set BINARY string on the GC heap.

   Every symbol here carries the full package prefix, including the static
   helpers, and that is not tidiness. The build derives its reserved-identifier
   list from the FIRST underscore component of every runtime name in lib/ and
   packages/, so a helper whose component was "z" reserved that letter and
   renamed a user method called `z` in every program that never heard of this
   package. The generated-C sweep is what showed it: two unrelated tests moved
   to the escaped spelling. One prefix in, one prefix claimed.

   The same rule is why no identifier is spelled out in this comment: the
   extraction greps the file, comments and all, so naming an example here
   would reserve the example. */
#include "spinel/runtime.h"
#include <string.h>
#include <stdlib.h>

/* ---------------------------------------------------------------- checksums */

/* CRC-32 (reflected polynomial 0xEDB88320), eight bytes a step. Row 0 is the
   table of the one-byte step; row k is the CRC of each byte value followed
   by k zero bytes, which lets the eight bytes of a step be looked up side
   by side and XORed:

     row[k][i] = (row[k-1][i] >> 8) ^ row[0][row[k-1][i] & 0xff]

   The rows are constants and not filled in on first use: threads run in
   parallel here, and a table built lazily is one more thing they would
   have to take turns on. */
static const uint32_t sp_zlib_crc_table[8][256] = {
  {
    0x00000000u, 0x77073096u, 0xee0e612cu, 0x990951bau, 0x076dc419u, 0x706af48fu,
    0xe963a535u, 0x9e6495a3u, 0x0edb8832u, 0x79dcb8a4u, 0xe0d5e91eu, 0x97d2d988u,
    0x09b64c2bu, 0x7eb17cbdu, 0xe7b82d07u, 0x90bf1d91u, 0x1db71064u, 0x6ab020f2u,
    0xf3b97148u, 0x84be41deu, 0x1adad47du, 0x6ddde4ebu, 0xf4d4b551u, 0x83d385c7u,
    0x136c9856u, 0x646ba8c0u, 0xfd62f97au, 0x8a65c9ecu, 0x14015c4fu, 0x63066cd9u,
    0xfa0f3d63u, 0x8d080df5u, 0x3b6e20c8u, 0x4c69105eu, 0xd56041e4u, 0xa2677172u,
    0x3c03e4d1u, 0x4b04d447u, 0xd20d85fdu, 0xa50ab56bu, 0x35b5a8fau, 0x42b2986cu,
    0xdbbbc9d6u, 0xacbcf940u, 0x32d86ce3u, 0x45df5c75u, 0xdcd60dcfu, 0xabd13d59u,
    0x26d930acu, 0x51de003au, 0xc8d75180u, 0xbfd06116u, 0x21b4f4b5u, 0x56b3c423u,
    0xcfba9599u, 0xb8bda50fu, 0x2802b89eu, 0x5f058808u, 0xc60cd9b2u, 0xb10be924u,
    0x2f6f7c87u, 0x58684c11u, 0xc1611dabu, 0xb6662d3du, 0x76dc4190u, 0x01db7106u,
    0x98d220bcu, 0xefd5102au, 0x71b18589u, 0x06b6b51fu, 0x9fbfe4a5u, 0xe8b8d433u,
    0x7807c9a2u, 0x0f00f934u, 0x9609a88eu, 0xe10e9818u, 0x7f6a0dbbu, 0x086d3d2du,
    0x91646c97u, 0xe6635c01u, 0x6b6b51f4u, 0x1c6c6162u, 0x856530d8u, 0xf262004eu,
    0x6c0695edu, 0x1b01a57bu, 0x8208f4c1u, 0xf50fc457u, 0x65b0d9c6u, 0x12b7e950u,
    0x8bbeb8eau, 0xfcb9887cu, 0x62dd1ddfu, 0x15da2d49u, 0x8cd37cf3u, 0xfbd44c65u,
    0x4db26158u, 0x3ab551ceu, 0xa3bc0074u, 0xd4bb30e2u, 0x4adfa541u, 0x3dd895d7u,
    0xa4d1c46du, 0xd3d6f4fbu, 0x4369e96au, 0x346ed9fcu, 0xad678846u, 0xda60b8d0u,
    0x44042d73u, 0x33031de5u, 0xaa0a4c5fu, 0xdd0d7cc9u, 0x5005713cu, 0x270241aau,
    0xbe0b1010u, 0xc90c2086u, 0x5768b525u, 0x206f85b3u, 0xb966d409u, 0xce61e49fu,
    0x5edef90eu, 0x29d9c998u, 0xb0d09822u, 0xc7d7a8b4u, 0x59b33d17u, 0x2eb40d81u,
    0xb7bd5c3bu, 0xc0ba6cadu, 0xedb88320u, 0x9abfb3b6u, 0x03b6e20cu, 0x74b1d29au,
    0xead54739u, 0x9dd277afu, 0x04db2615u, 0x73dc1683u, 0xe3630b12u, 0x94643b84u,
    0x0d6d6a3eu, 0x7a6a5aa8u, 0xe40ecf0bu, 0x9309ff9du, 0x0a00ae27u, 0x7d079eb1u,
    0xf00f9344u, 0x8708a3d2u, 0x1e01f268u, 0x6906c2feu, 0xf762575du, 0x806567cbu,
    0x196c3671u, 0x6e6b06e7u, 0xfed41b76u, 0x89d32be0u, 0x10da7a5au, 0x67dd4accu,
    0xf9b9df6fu, 0x8ebeeff9u, 0x17b7be43u, 0x60b08ed5u, 0xd6d6a3e8u, 0xa1d1937eu,
    0x38d8c2c4u, 0x4fdff252u, 0xd1bb67f1u, 0xa6bc5767u, 0x3fb506ddu, 0x48b2364bu,
    0xd80d2bdau, 0xaf0a1b4cu, 0x36034af6u, 0x41047a60u, 0xdf60efc3u, 0xa867df55u,
    0x316e8eefu, 0x4669be79u, 0xcb61b38cu, 0xbc66831au, 0x256fd2a0u, 0x5268e236u,
    0xcc0c7795u, 0xbb0b4703u, 0x220216b9u, 0x5505262fu, 0xc5ba3bbeu, 0xb2bd0b28u,
    0x2bb45a92u, 0x5cb36a04u, 0xc2d7ffa7u, 0xb5d0cf31u, 0x2cd99e8bu, 0x5bdeae1du,
    0x9b64c2b0u, 0xec63f226u, 0x756aa39cu, 0x026d930au, 0x9c0906a9u, 0xeb0e363fu,
    0x72076785u, 0x05005713u, 0x95bf4a82u, 0xe2b87a14u, 0x7bb12baeu, 0x0cb61b38u,
    0x92d28e9bu, 0xe5d5be0du, 0x7cdcefb7u, 0x0bdbdf21u, 0x86d3d2d4u, 0xf1d4e242u,
    0x68ddb3f8u, 0x1fda836eu, 0x81be16cdu, 0xf6b9265bu, 0x6fb077e1u, 0x18b74777u,
    0x88085ae6u, 0xff0f6a70u, 0x66063bcau, 0x11010b5cu, 0x8f659effu, 0xf862ae69u,
    0x616bffd3u, 0x166ccf45u, 0xa00ae278u, 0xd70dd2eeu, 0x4e048354u, 0x3903b3c2u,
    0xa7672661u, 0xd06016f7u, 0x4969474du, 0x3e6e77dbu, 0xaed16a4au, 0xd9d65adcu,
    0x40df0b66u, 0x37d83bf0u, 0xa9bcae53u, 0xdebb9ec5u, 0x47b2cf7fu, 0x30b5ffe9u,
    0xbdbdf21cu, 0xcabac28au, 0x53b39330u, 0x24b4a3a6u, 0xbad03605u, 0xcdd70693u,
    0x54de5729u, 0x23d967bfu, 0xb3667a2eu, 0xc4614ab8u, 0x5d681b02u, 0x2a6f2b94u,
    0xb40bbe37u, 0xc30c8ea1u, 0x5a05df1bu, 0x2d02ef8du
  },
  {
    0x00000000u, 0x191b3141u, 0x32366282u, 0x2b2d53c3u, 0x646cc504u, 0x7d77f445u,
    0x565aa786u, 0x4f4196c7u, 0xc8d98a08u, 0xd1c2bb49u, 0xfaefe88au, 0xe3f4d9cbu,
    0xacb54f0cu, 0xb5ae7e4du, 0x9e832d8eu, 0x87981ccfu, 0x4ac21251u, 0x53d92310u,
    0x78f470d3u, 0x61ef4192u, 0x2eaed755u, 0x37b5e614u, 0x1c98b5d7u, 0x05838496u,
    0x821b9859u, 0x9b00a918u, 0xb02dfadbu, 0xa936cb9au, 0xe6775d5du, 0xff6c6c1cu,
    0xd4413fdfu, 0xcd5a0e9eu, 0x958424a2u, 0x8c9f15e3u, 0xa7b24620u, 0xbea97761u,
    0xf1e8e1a6u, 0xe8f3d0e7u, 0xc3de8324u, 0xdac5b265u, 0x5d5daeaau, 0x44469febu,
    0x6f6bcc28u, 0x7670fd69u, 0x39316baeu, 0x202a5aefu, 0x0b07092cu, 0x121c386du,
    0xdf4636f3u, 0xc65d07b2u, 0xed705471u, 0xf46b6530u, 0xbb2af3f7u, 0xa231c2b6u,
    0x891c9175u, 0x9007a034u, 0x179fbcfbu, 0x0e848dbau, 0x25a9de79u, 0x3cb2ef38u,
    0x73f379ffu, 0x6ae848beu, 0x41c51b7du, 0x58de2a3cu, 0xf0794f05u, 0xe9627e44u,
    0xc24f2d87u, 0xdb541cc6u, 0x94158a01u, 0x8d0ebb40u, 0xa623e883u, 0xbf38d9c2u,
    0x38a0c50du, 0x21bbf44cu, 0x0a96a78fu, 0x138d96ceu, 0x5ccc0009u, 0x45d73148u,
    0x6efa628bu, 0x77e153cau, 0xbabb5d54u, 0xa3a06c15u, 0x888d3fd6u, 0x91960e97u,
    0xded79850u, 0xc7cca911u, 0xece1fad2u, 0xf5facb93u, 0x7262d75cu, 0x6b79e61du,
    0x4054b5deu, 0x594f849fu, 0x160e1258u, 0x0f152319u, 0x243870dau, 0x3d23419bu,
    0x65fd6ba7u, 0x7ce65ae6u, 0x57cb0925u, 0x4ed03864u, 0x0191aea3u, 0x188a9fe2u,
    0x33a7cc21u, 0x2abcfd60u, 0xad24e1afu, 0xb43fd0eeu, 0x9f12832du, 0x8609b26cu,
    0xc94824abu, 0xd05315eau, 0xfb7e4629u, 0xe2657768u, 0x2f3f79f6u, 0x362448b7u,
    0x1d091b74u, 0x04122a35u, 0x4b53bcf2u, 0x52488db3u, 0x7965de70u, 0x607eef31u,
    0xe7e6f3feu, 0xfefdc2bfu, 0xd5d0917cu, 0xcccba03du, 0x838a36fau, 0x9a9107bbu,
    0xb1bc5478u, 0xa8a76539u, 0x3b83984bu, 0x2298a90au, 0x09b5fac9u, 0x10aecb88u,
    0x5fef5d4fu, 0x46f46c0eu, 0x6dd93fcdu, 0x74c20e8cu, 0xf35a1243u, 0xea412302u,
    0xc16c70c1u, 0xd8774180u, 0x9736d747u, 0x8e2de606u, 0xa500b5c5u, 0xbc1b8484u,
    0x71418a1au, 0x685abb5bu, 0x4377e898u, 0x5a6cd9d9u, 0x152d4f1eu, 0x0c367e5fu,
    0x271b2d9cu, 0x3e001cddu, 0xb9980012u, 0xa0833153u, 0x8bae6290u, 0x92b553d1u,
    0xddf4c516u, 0xc4eff457u, 0xefc2a794u, 0xf6d996d5u, 0xae07bce9u, 0xb71c8da8u,
    0x9c31de6bu, 0x852aef2au, 0xca6b79edu, 0xd37048acu, 0xf85d1b6fu, 0xe1462a2eu,
    0x66de36e1u, 0x7fc507a0u, 0x54e85463u, 0x4df36522u, 0x02b2f3e5u, 0x1ba9c2a4u,
    0x30849167u, 0x299fa026u, 0xe4c5aeb8u, 0xfdde9ff9u, 0xd6f3cc3au, 0xcfe8fd7bu,
    0x80a96bbcu, 0x99b25afdu, 0xb29f093eu, 0xab84387fu, 0x2c1c24b0u, 0x350715f1u,
    0x1e2a4632u, 0x07317773u, 0x4870e1b4u, 0x516bd0f5u, 0x7a468336u, 0x635db277u,
    0xcbfad74eu, 0xd2e1e60fu, 0xf9ccb5ccu, 0xe0d7848du, 0xaf96124au, 0xb68d230bu,
    0x9da070c8u, 0x84bb4189u, 0x03235d46u, 0x1a386c07u, 0x31153fc4u, 0x280e0e85u,
    0x674f9842u, 0x7e54a903u, 0x5579fac0u, 0x4c62cb81u, 0x8138c51fu, 0x9823f45eu,
    0xb30ea79du, 0xaa1596dcu, 0xe554001bu, 0xfc4f315au, 0xd7626299u, 0xce7953d8u,
    0x49e14f17u, 0x50fa7e56u, 0x7bd72d95u, 0x62cc1cd4u, 0x2d8d8a13u, 0x3496bb52u,
    0x1fbbe891u, 0x06a0d9d0u, 0x5e7ef3ecu, 0x4765c2adu, 0x6c48916eu, 0x7553a02fu,
    0x3a1236e8u, 0x230907a9u, 0x0824546au, 0x113f652bu, 0x96a779e4u, 0x8fbc48a5u,
    0xa4911b66u, 0xbd8a2a27u, 0xf2cbbce0u, 0xebd08da1u, 0xc0fdde62u, 0xd9e6ef23u,
    0x14bce1bdu, 0x0da7d0fcu, 0x268a833fu, 0x3f91b27eu, 0x70d024b9u, 0x69cb15f8u,
    0x42e6463bu, 0x5bfd777au, 0xdc656bb5u, 0xc57e5af4u, 0xee530937u, 0xf7483876u,
    0xb809aeb1u, 0xa1129ff0u, 0x8a3fcc33u, 0x9324fd72u
  },
  {
    0x00000000u, 0x01c26a37u, 0x0384d46eu, 0x0246be59u, 0x0709a8dcu, 0x06cbc2ebu,
    0x048d7cb2u, 0x054f1685u, 0x0e1351b8u, 0x0fd13b8fu, 0x0d9785d6u, 0x0c55efe1u,
    0x091af964u, 0x08d89353u, 0x0a9e2d0au, 0x0b5c473du, 0x1c26a370u, 0x1de4c947u,
    0x1fa2771eu, 0x1e601d29u, 0x1b2f0bacu, 0x1aed619bu, 0x18abdfc2u, 0x1969b5f5u,
    0x1235f2c8u, 0x13f798ffu, 0x11b126a6u, 0x10734c91u, 0x153c5a14u, 0x14fe3023u,
    0x16b88e7au, 0x177ae44du, 0x384d46e0u, 0x398f2cd7u, 0x3bc9928eu, 0x3a0bf8b9u,
    0x3f44ee3cu, 0x3e86840bu, 0x3cc03a52u, 0x3d025065u, 0x365e1758u, 0x379c7d6fu,
    0x35dac336u, 0x3418a901u, 0x3157bf84u, 0x3095d5b3u, 0x32d36beau, 0x331101ddu,
    0x246be590u, 0x25a98fa7u, 0x27ef31feu, 0x262d5bc9u, 0x23624d4cu, 0x22a0277bu,
    0x20e69922u, 0x2124f315u, 0x2a78b428u, 0x2bbade1fu, 0x29fc6046u, 0x283e0a71u,
    0x2d711cf4u, 0x2cb376c3u, 0x2ef5c89au, 0x2f37a2adu, 0x709a8dc0u, 0x7158e7f7u,
    0x731e59aeu, 0x72dc3399u, 0x7793251cu, 0x76514f2bu, 0x7417f172u, 0x75d59b45u,
    0x7e89dc78u, 0x7f4bb64fu, 0x7d0d0816u, 0x7ccf6221u, 0x798074a4u, 0x78421e93u,
    0x7a04a0cau, 0x7bc6cafdu, 0x6cbc2eb0u, 0x6d7e4487u, 0x6f38fadeu, 0x6efa90e9u,
    0x6bb5866cu, 0x6a77ec5bu, 0x68315202u, 0x69f33835u, 0x62af7f08u, 0x636d153fu,
    0x612bab66u, 0x60e9c151u, 0x65a6d7d4u, 0x6464bde3u, 0x662203bau, 0x67e0698du,
    0x48d7cb20u, 0x4915a117u, 0x4b531f4eu, 0x4a917579u, 0x4fde63fcu, 0x4e1c09cbu,
    0x4c5ab792u, 0x4d98dda5u, 0x46c49a98u, 0x4706f0afu, 0x45404ef6u, 0x448224c1u,
    0x41cd3244u, 0x400f5873u, 0x4249e62au, 0x438b8c1du, 0x54f16850u, 0x55330267u,
    0x5775bc3eu, 0x56b7d609u, 0x53f8c08cu, 0x523aaabbu, 0x507c14e2u, 0x51be7ed5u,
    0x5ae239e8u, 0x5b2053dfu, 0x5966ed86u, 0x58a487b1u, 0x5deb9134u, 0x5c29fb03u,
    0x5e6f455au, 0x5fad2f6du, 0xe1351b80u, 0xe0f771b7u, 0xe2b1cfeeu, 0xe373a5d9u,
    0xe63cb35cu, 0xe7fed96bu, 0xe5b86732u, 0xe47a0d05u, 0xef264a38u, 0xeee4200fu,
    0xeca29e56u, 0xed60f461u, 0xe82fe2e4u, 0xe9ed88d3u, 0xebab368au, 0xea695cbdu,
    0xfd13b8f0u, 0xfcd1d2c7u, 0xfe976c9eu, 0xff5506a9u, 0xfa1a102cu, 0xfbd87a1bu,
    0xf99ec442u, 0xf85cae75u, 0xf300e948u, 0xf2c2837fu, 0xf0843d26u, 0xf1465711u,
    0xf4094194u, 0xf5cb2ba3u, 0xf78d95fau, 0xf64fffcdu, 0xd9785d60u, 0xd8ba3757u,
    0xdafc890eu, 0xdb3ee339u, 0xde71f5bcu, 0xdfb39f8bu, 0xddf521d2u, 0xdc374be5u,
    0xd76b0cd8u, 0xd6a966efu, 0xd4efd8b6u, 0xd52db281u, 0xd062a404u, 0xd1a0ce33u,
    0xd3e6706au, 0xd2241a5du, 0xc55efe10u, 0xc49c9427u, 0xc6da2a7eu, 0xc7184049u,
    0xc25756ccu, 0xc3953cfbu, 0xc1d382a2u, 0xc011e895u, 0xcb4dafa8u, 0xca8fc59fu,
    0xc8c97bc6u, 0xc90b11f1u, 0xcc440774u, 0xcd866d43u, 0xcfc0d31au, 0xce02b92du,
    0x91af9640u, 0x906dfc77u, 0x922b422eu, 0x93e92819u, 0x96a63e9cu, 0x976454abu,
    0x9522eaf2u, 0x94e080c5u, 0x9fbcc7f8u, 0x9e7eadcfu, 0x9c381396u, 0x9dfa79a1u,
    0x98b56f24u, 0x99770513u, 0x9b31bb4au, 0x9af3d17du, 0x8d893530u, 0x8c4b5f07u,
    0x8e0de15eu, 0x8fcf8b69u, 0x8a809decu, 0x8b42f7dbu, 0x89044982u, 0x88c623b5u,
    0x839a6488u, 0x82580ebfu, 0x801eb0e6u, 0x81dcdad1u, 0x8493cc54u, 0x8551a663u,
    0x8717183au, 0x86d5720du, 0xa9e2d0a0u, 0xa820ba97u, 0xaa6604ceu, 0xaba46ef9u,
    0xaeeb787cu, 0xaf29124bu, 0xad6fac12u, 0xacadc625u, 0xa7f18118u, 0xa633eb2fu,
    0xa4755576u, 0xa5b73f41u, 0xa0f829c4u, 0xa13a43f3u, 0xa37cfdaau, 0xa2be979du,
    0xb5c473d0u, 0xb40619e7u, 0xb640a7beu, 0xb782cd89u, 0xb2cddb0cu, 0xb30fb13bu,
    0xb1490f62u, 0xb08b6555u, 0xbbd72268u, 0xba15485fu, 0xb853f606u, 0xb9919c31u,
    0xbcde8ab4u, 0xbd1ce083u, 0xbf5a5edau, 0xbe9834edu
  },
  {
    0x00000000u, 0xb8bc6765u, 0xaa09c88bu, 0x12b5afeeu, 0x8f629757u, 0x37def032u,
    0x256b5fdcu, 0x9dd738b9u, 0xc5b428efu, 0x7d084f8au, 0x6fbde064u, 0xd7018701u,
    0x4ad6bfb8u, 0xf26ad8ddu, 0xe0df7733u, 0x58631056u, 0x5019579fu, 0xe8a530fau,
    0xfa109f14u, 0x42acf871u, 0xdf7bc0c8u, 0x67c7a7adu, 0x75720843u, 0xcdce6f26u,
    0x95ad7f70u, 0x2d111815u, 0x3fa4b7fbu, 0x8718d09eu, 0x1acfe827u, 0xa2738f42u,
    0xb0c620acu, 0x087a47c9u, 0xa032af3eu, 0x188ec85bu, 0x0a3b67b5u, 0xb28700d0u,
    0x2f503869u, 0x97ec5f0cu, 0x8559f0e2u, 0x3de59787u, 0x658687d1u, 0xdd3ae0b4u,
    0xcf8f4f5au, 0x7733283fu, 0xeae41086u, 0x525877e3u, 0x40edd80du, 0xf851bf68u,
    0xf02bf8a1u, 0x48979fc4u, 0x5a22302au, 0xe29e574fu, 0x7f496ff6u, 0xc7f50893u,
    0xd540a77du, 0x6dfcc018u, 0x359fd04eu, 0x8d23b72bu, 0x9f9618c5u, 0x272a7fa0u,
    0xbafd4719u, 0x0241207cu, 0x10f48f92u, 0xa848e8f7u, 0x9b14583du, 0x23a83f58u,
    0x311d90b6u, 0x89a1f7d3u, 0x1476cf6au, 0xaccaa80fu, 0xbe7f07e1u, 0x06c36084u,
    0x5ea070d2u, 0xe61c17b7u, 0xf4a9b859u, 0x4c15df3cu, 0xd1c2e785u, 0x697e80e0u,
    0x7bcb2f0eu, 0xc377486bu, 0xcb0d0fa2u, 0x73b168c7u, 0x6104c729u, 0xd9b8a04cu,
    0x446f98f5u, 0xfcd3ff90u, 0xee66507eu, 0x56da371bu, 0x0eb9274du, 0xb6054028u,
    0xa4b0efc6u, 0x1c0c88a3u, 0x81dbb01au, 0x3967d77fu, 0x2bd27891u, 0x936e1ff4u,
    0x3b26f703u, 0x839a9066u, 0x912f3f88u, 0x299358edu, 0xb4446054u, 0x0cf80731u,
    0x1e4da8dfu, 0xa6f1cfbau, 0xfe92dfecu, 0x462eb889u, 0x549b1767u, 0xec277002u,
    0x71f048bbu, 0xc94c2fdeu, 0xdbf98030u, 0x6345e755u, 0x6b3fa09cu, 0xd383c7f9u,
    0xc1366817u, 0x798a0f72u, 0xe45d37cbu, 0x5ce150aeu, 0x4e54ff40u, 0xf6e89825u,
    0xae8b8873u, 0x1637ef16u, 0x048240f8u, 0xbc3e279du, 0x21e91f24u, 0x99557841u,
    0x8be0d7afu, 0x335cb0cau, 0xed59b63bu, 0x55e5d15eu, 0x47507eb0u, 0xffec19d5u,
    0x623b216cu, 0xda874609u, 0xc832e9e7u, 0x708e8e82u, 0x28ed9ed4u, 0x9051f9b1u,
    0x82e4565fu, 0x3a58313au, 0xa78f0983u, 0x1f336ee6u, 0x0d86c108u, 0xb53aa66du,
    0xbd40e1a4u, 0x05fc86c1u, 0x1749292fu, 0xaff54e4au, 0x322276f3u, 0x8a9e1196u,
    0x982bbe78u, 0x2097d91du, 0x78f4c94bu, 0xc048ae2eu, 0xd2fd01c0u, 0x6a4166a5u,
    0xf7965e1cu, 0x4f2a3979u, 0x5d9f9697u, 0xe523f1f2u, 0x4d6b1905u, 0xf5d77e60u,
    0xe762d18eu, 0x5fdeb6ebu, 0xc2098e52u, 0x7ab5e937u, 0x680046d9u, 0xd0bc21bcu,
    0x88df31eau, 0x3063568fu, 0x22d6f961u, 0x9a6a9e04u, 0x07bda6bdu, 0xbf01c1d8u,
    0xadb46e36u, 0x15080953u, 0x1d724e9au, 0xa5ce29ffu, 0xb77b8611u, 0x0fc7e174u,
    0x9210d9cdu, 0x2aacbea8u, 0x38191146u, 0x80a57623u, 0xd8c66675u, 0x607a0110u,
    0x72cfaefeu, 0xca73c99bu, 0x57a4f122u, 0xef189647u, 0xfdad39a9u, 0x45115eccu,
    0x764dee06u, 0xcef18963u, 0xdc44268du, 0x64f841e8u, 0xf92f7951u, 0x41931e34u,
    0x5326b1dau, 0xeb9ad6bfu, 0xb3f9c6e9u, 0x0b45a18cu, 0x19f00e62u, 0xa14c6907u,
    0x3c9b51beu, 0x842736dbu, 0x96929935u, 0x2e2efe50u, 0x2654b999u, 0x9ee8defcu,
    0x8c5d7112u, 0x34e11677u, 0xa9362eceu, 0x118a49abu, 0x033fe645u, 0xbb838120u,
    0xe3e09176u, 0x5b5cf613u, 0x49e959fdu, 0xf1553e98u, 0x6c820621u, 0xd43e6144u,
    0xc68bceaau, 0x7e37a9cfu, 0xd67f4138u, 0x6ec3265du, 0x7c7689b3u, 0xc4caeed6u,
    0x591dd66fu, 0xe1a1b10au, 0xf3141ee4u, 0x4ba87981u, 0x13cb69d7u, 0xab770eb2u,
    0xb9c2a15cu, 0x017ec639u, 0x9ca9fe80u, 0x241599e5u, 0x36a0360bu, 0x8e1c516eu,
    0x866616a7u, 0x3eda71c2u, 0x2c6fde2cu, 0x94d3b949u, 0x090481f0u, 0xb1b8e695u,
    0xa30d497bu, 0x1bb12e1eu, 0x43d23e48u, 0xfb6e592du, 0xe9dbf6c3u, 0x516791a6u,
    0xccb0a91fu, 0x740cce7au, 0x66b96194u, 0xde0506f1u
  },
  {
    0x00000000u, 0x3d6029b0u, 0x7ac05360u, 0x47a07ad0u, 0xf580a6c0u, 0xc8e08f70u,
    0x8f40f5a0u, 0xb220dc10u, 0x30704bc1u, 0x0d106271u, 0x4ab018a1u, 0x77d03111u,
    0xc5f0ed01u, 0xf890c4b1u, 0xbf30be61u, 0x825097d1u, 0x60e09782u, 0x5d80be32u,
    0x1a20c4e2u, 0x2740ed52u, 0x95603142u, 0xa80018f2u, 0xefa06222u, 0xd2c04b92u,
    0x5090dc43u, 0x6df0f5f3u, 0x2a508f23u, 0x1730a693u, 0xa5107a83u, 0x98705333u,
    0xdfd029e3u, 0xe2b00053u, 0xc1c12f04u, 0xfca106b4u, 0xbb017c64u, 0x866155d4u,
    0x344189c4u, 0x0921a074u, 0x4e81daa4u, 0x73e1f314u, 0xf1b164c5u, 0xccd14d75u,
    0x8b7137a5u, 0xb6111e15u, 0x0431c205u, 0x3951ebb5u, 0x7ef19165u, 0x4391b8d5u,
    0xa121b886u, 0x9c419136u, 0xdbe1ebe6u, 0xe681c256u, 0x54a11e46u, 0x69c137f6u,
    0x2e614d26u, 0x13016496u, 0x9151f347u, 0xac31daf7u, 0xeb91a027u, 0xd6f18997u,
    0x64d15587u, 0x59b17c37u, 0x1e1106e7u, 0x23712f57u, 0x58f35849u, 0x659371f9u,
    0x22330b29u, 0x1f532299u, 0xad73fe89u, 0x9013d739u, 0xd7b3ade9u, 0xead38459u,
    0x68831388u, 0x55e33a38u, 0x124340e8u, 0x2f236958u, 0x9d03b548u, 0xa0639cf8u,
    0xe7c3e628u, 0xdaa3cf98u, 0x3813cfcbu, 0x0573e67bu, 0x42d39cabu, 0x7fb3b51bu,
    0xcd93690bu, 0xf0f340bbu, 0xb7533a6bu, 0x8a3313dbu, 0x0863840au, 0x3503adbau,
    0x72a3d76au, 0x4fc3fedau, 0xfde322cau, 0xc0830b7au, 0x872371aau, 0xba43581au,
    0x9932774du, 0xa4525efdu, 0xe3f2242du, 0xde920d9du, 0x6cb2d18du, 0x51d2f83du,
    0x167282edu, 0x2b12ab5du, 0xa9423c8cu, 0x9422153cu, 0xd3826fecu, 0xeee2465cu,
    0x5cc29a4cu, 0x61a2b3fcu, 0x2602c92cu, 0x1b62e09cu, 0xf9d2e0cfu, 0xc4b2c97fu,
    0x8312b3afu, 0xbe729a1fu, 0x0c52460fu, 0x31326fbfu, 0x7692156fu, 0x4bf23cdfu,
    0xc9a2ab0eu, 0xf4c282beu, 0xb362f86eu, 0x8e02d1deu, 0x3c220dceu, 0x0142247eu,
    0x46e25eaeu, 0x7b82771eu, 0xb1e6b092u, 0x8c869922u, 0xcb26e3f2u, 0xf646ca42u,
    0x44661652u, 0x79063fe2u, 0x3ea64532u, 0x03c66c82u, 0x8196fb53u, 0xbcf6d2e3u,
    0xfb56a833u, 0xc6368183u, 0x74165d93u, 0x49767423u, 0x0ed60ef3u, 0x33b62743u,
    0xd1062710u, 0xec660ea0u, 0xabc67470u, 0x96a65dc0u, 0x248681d0u, 0x19e6a860u,
    0x5e46d2b0u, 0x6326fb00u, 0xe1766cd1u, 0xdc164561u, 0x9bb63fb1u, 0xa6d61601u,
    0x14f6ca11u, 0x2996e3a1u, 0x6e369971u, 0x5356b0c1u, 0x70279f96u, 0x4d47b626u,
    0x0ae7ccf6u, 0x3787e546u, 0x85a73956u, 0xb8c710e6u, 0xff676a36u, 0xc2074386u,
    0x4057d457u, 0x7d37fde7u, 0x3a978737u, 0x07f7ae87u, 0xb5d77297u, 0x88b75b27u,
    0xcf1721f7u, 0xf2770847u, 0x10c70814u, 0x2da721a4u, 0x6a075b74u, 0x576772c4u,
    0xe547aed4u, 0xd8278764u, 0x9f87fdb4u, 0xa2e7d404u, 0x20b743d5u, 0x1dd76a65u,
    0x5a7710b5u, 0x67173905u, 0xd537e515u, 0xe857cca5u, 0xaff7b675u, 0x92979fc5u,
    0xe915e8dbu, 0xd475c16bu, 0x93d5bbbbu, 0xaeb5920bu, 0x1c954e1bu, 0x21f567abu,
    0x66551d7bu, 0x5b3534cbu, 0xd965a31au, 0xe4058aaau, 0xa3a5f07au, 0x9ec5d9cau,
    0x2ce505dau, 0x11852c6au, 0x562556bau, 0x6b457f0au, 0x89f57f59u, 0xb49556e9u,
    0xf3352c39u, 0xce550589u, 0x7c75d999u, 0x4115f029u, 0x06b58af9u, 0x3bd5a349u,
    0xb9853498u, 0x84e51d28u, 0xc34567f8u, 0xfe254e48u, 0x4c059258u, 0x7165bbe8u,
    0x36c5c138u, 0x0ba5e888u, 0x28d4c7dfu, 0x15b4ee6fu, 0x521494bfu, 0x6f74bd0fu,
    0xdd54611fu, 0xe03448afu, 0xa794327fu, 0x9af41bcfu, 0x18a48c1eu, 0x25c4a5aeu,
    0x6264df7eu, 0x5f04f6ceu, 0xed242adeu, 0xd044036eu, 0x97e479beu, 0xaa84500eu,
    0x4834505du, 0x755479edu, 0x32f4033du, 0x0f942a8du, 0xbdb4f69du, 0x80d4df2du,
    0xc774a5fdu, 0xfa148c4du, 0x78441b9cu, 0x4524322cu, 0x028448fcu, 0x3fe4614cu,
    0x8dc4bd5cu, 0xb0a494ecu, 0xf704ee3cu, 0xca64c78cu
  },
  {
    0x00000000u, 0xcb5cd3a5u, 0x4dc8a10bu, 0x869472aeu, 0x9b914216u, 0x50cd91b3u,
    0xd659e31du, 0x1d0530b8u, 0xec53826du, 0x270f51c8u, 0xa19b2366u, 0x6ac7f0c3u,
    0x77c2c07bu, 0xbc9e13deu, 0x3a0a6170u, 0xf156b2d5u, 0x03d6029bu, 0xc88ad13eu,
    0x4e1ea390u, 0x85427035u, 0x9847408du, 0x531b9328u, 0xd58fe186u, 0x1ed33223u,
    0xef8580f6u, 0x24d95353u, 0xa24d21fdu, 0x6911f258u, 0x7414c2e0u, 0xbf481145u,
    0x39dc63ebu, 0xf280b04eu, 0x07ac0536u, 0xccf0d693u, 0x4a64a43du, 0x81387798u,
    0x9c3d4720u, 0x57619485u, 0xd1f5e62bu, 0x1aa9358eu, 0xebff875bu, 0x20a354feu,
    0xa6372650u, 0x6d6bf5f5u, 0x706ec54du, 0xbb3216e8u, 0x3da66446u, 0xf6fab7e3u,
    0x047a07adu, 0xcf26d408u, 0x49b2a6a6u, 0x82ee7503u, 0x9feb45bbu, 0x54b7961eu,
    0xd223e4b0u, 0x197f3715u, 0xe82985c0u, 0x23755665u, 0xa5e124cbu, 0x6ebdf76eu,
    0x73b8c7d6u, 0xb8e41473u, 0x3e7066ddu, 0xf52cb578u, 0x0f580a6cu, 0xc404d9c9u,
    0x4290ab67u, 0x89cc78c2u, 0x94c9487au, 0x5f959bdfu, 0xd901e971u, 0x125d3ad4u,
    0xe30b8801u, 0x28575ba4u, 0xaec3290au, 0x659ffaafu, 0x789aca17u, 0xb3c619b2u,
    0x35526b1cu, 0xfe0eb8b9u, 0x0c8e08f7u, 0xc7d2db52u, 0x4146a9fcu, 0x8a1a7a59u,
    0x971f4ae1u, 0x5c439944u, 0xdad7ebeau, 0x118b384fu, 0xe0dd8a9au, 0x2b81593fu,
    0xad152b91u, 0x6649f834u, 0x7b4cc88cu, 0xb0101b29u, 0x36846987u, 0xfdd8ba22u,
    0x08f40f5au, 0xc3a8dcffu, 0x453cae51u, 0x8e607df4u, 0x93654d4cu, 0x58399ee9u,
    0xdeadec47u, 0x15f13fe2u, 0xe4a78d37u, 0x2ffb5e92u, 0xa96f2c3cu, 0x6233ff99u,
    0x7f36cf21u, 0xb46a1c84u, 0x32fe6e2au, 0xf9a2bd8fu, 0x0b220dc1u, 0xc07ede64u,
    0x46eaaccau, 0x8db67f6fu, 0x90b34fd7u, 0x5bef9c72u, 0xdd7beedcu, 0x16273d79u,
    0xe7718facu, 0x2c2d5c09u, 0xaab92ea7u, 0x61e5fd02u, 0x7ce0cdbau, 0xb7bc1e1fu,
    0x31286cb1u, 0xfa74bf14u, 0x1eb014d8u, 0xd5ecc77du, 0x5378b5d3u, 0x98246676u,
    0x852156ceu, 0x4e7d856bu, 0xc8e9f7c5u, 0x03b52460u, 0xf2e396b5u, 0x39bf4510u,
    0xbf2b37beu, 0x7477e41bu, 0x6972d4a3u, 0xa22e0706u, 0x24ba75a8u, 0xefe6a60du,
    0x1d661643u, 0xd63ac5e6u, 0x50aeb748u, 0x9bf264edu, 0x86f75455u, 0x4dab87f0u,
    0xcb3ff55eu, 0x006326fbu, 0xf135942eu, 0x3a69478bu, 0xbcfd3525u, 0x77a1e680u,
    0x6aa4d638u, 0xa1f8059du, 0x276c7733u, 0xec30a496u, 0x191c11eeu, 0xd240c24bu,
    0x54d4b0e5u, 0x9f886340u, 0x828d53f8u, 0x49d1805du, 0xcf45f2f3u, 0x04192156u,
    0xf54f9383u, 0x3e134026u, 0xb8873288u, 0x73dbe12du, 0x6eded195u, 0xa5820230u,
    0x2316709eu, 0xe84aa33bu, 0x1aca1375u, 0xd196c0d0u, 0x5702b27eu, 0x9c5e61dbu,
    0x815b5163u, 0x4a0782c6u, 0xcc93f068u, 0x07cf23cdu, 0xf6999118u, 0x3dc542bdu,
    0xbb513013u, 0x700de3b6u, 0x6d08d30eu, 0xa65400abu, 0x20c07205u, 0xeb9ca1a0u,
    0x11e81eb4u, 0xdab4cd11u, 0x5c20bfbfu, 0x977c6c1au, 0x8a795ca2u, 0x41258f07u,
    0xc7b1fda9u, 0x0ced2e0cu, 0xfdbb9cd9u, 0x36e74f7cu, 0xb0733dd2u, 0x7b2fee77u,
    0x662adecfu, 0xad760d6au, 0x2be27fc4u, 0xe0beac61u, 0x123e1c2fu, 0xd962cf8au,
    0x5ff6bd24u, 0x94aa6e81u, 0x89af5e39u, 0x42f38d9cu, 0xc467ff32u, 0x0f3b2c97u,
    0xfe6d9e42u, 0x35314de7u, 0xb3a53f49u, 0x78f9ececu, 0x65fcdc54u, 0xaea00ff1u,
    0x28347d5fu, 0xe368aefau, 0x16441b82u, 0xdd18c827u, 0x5b8cba89u, 0x90d0692cu,
    0x8dd55994u, 0x46898a31u, 0xc01df89fu, 0x0b412b3au, 0xfa1799efu, 0x314b4a4au,
    0xb7df38e4u, 0x7c83eb41u, 0x6186dbf9u, 0xaada085cu, 0x2c4e7af2u, 0xe712a957u,
    0x15921919u, 0xdececabcu, 0x585ab812u, 0x93066bb7u, 0x8e035b0fu, 0x455f88aau,
    0xc3cbfa04u, 0x089729a1u, 0xf9c19b74u, 0x329d48d1u, 0xb4093a7fu, 0x7f55e9dau,
    0x6250d962u, 0xa90c0ac7u, 0x2f987869u, 0xe4c4abccu
  },
  {
    0x00000000u, 0xa6770bb4u, 0x979f1129u, 0x31e81a9du, 0xf44f2413u, 0x52382fa7u,
    0x63d0353au, 0xc5a73e8eu, 0x33ef4e67u, 0x959845d3u, 0xa4705f4eu, 0x020754fau,
    0xc7a06a74u, 0x61d761c0u, 0x503f7b5du, 0xf64870e9u, 0x67de9cceu, 0xc1a9977au,
    0xf0418de7u, 0x56368653u, 0x9391b8ddu, 0x35e6b369u, 0x040ea9f4u, 0xa279a240u,
    0x5431d2a9u, 0xf246d91du, 0xc3aec380u, 0x65d9c834u, 0xa07ef6bau, 0x0609fd0eu,
    0x37e1e793u, 0x9196ec27u, 0xcfbd399cu, 0x69ca3228u, 0x582228b5u, 0xfe552301u,
    0x3bf21d8fu, 0x9d85163bu, 0xac6d0ca6u, 0x0a1a0712u, 0xfc5277fbu, 0x5a257c4fu,
    0x6bcd66d2u, 0xcdba6d66u, 0x081d53e8u, 0xae6a585cu, 0x9f8242c1u, 0x39f54975u,
    0xa863a552u, 0x0e14aee6u, 0x3ffcb47bu, 0x998bbfcfu, 0x5c2c8141u, 0xfa5b8af5u,
    0xcbb39068u, 0x6dc49bdcu, 0x9b8ceb35u, 0x3dfbe081u, 0x0c13fa1cu, 0xaa64f1a8u,
    0x6fc3cf26u, 0xc9b4c492u, 0xf85cde0fu, 0x5e2bd5bbu, 0x440b7579u, 0xe27c7ecdu,
    0xd3946450u, 0x75e36fe4u, 0xb044516au, 0x16335adeu, 0x27db4043u, 0x81ac4bf7u,
    0x77e43b1eu, 0xd19330aau, 0xe07b2a37u, 0x460c2183u, 0x83ab1f0du, 0x25dc14b9u,
    0x14340e24u, 0xb2430590u, 0x23d5e9b7u, 0x85a2e203u, 0xb44af89eu, 0x123df32au,
    0xd79acda4u, 0x71edc610u, 0x4005dc8du, 0xe672d739u, 0x103aa7d0u, 0xb64dac64u,
    0x87a5b6f9u, 0x21d2bd4du, 0xe47583c3u, 0x42028877u, 0x73ea92eau, 0xd59d995eu,
    0x8bb64ce5u, 0x2dc14751u, 0x1c295dccu, 0xba5e5678u, 0x7ff968f6u, 0xd98e6342u,
    0xe86679dfu, 0x4e11726bu, 0xb8590282u, 0x1e2e0936u, 0x2fc613abu, 0x89b1181fu,
    0x4c162691u, 0xea612d25u, 0xdb8937b8u, 0x7dfe3c0cu, 0xec68d02bu, 0x4a1fdb9fu,
    0x7bf7c102u, 0xdd80cab6u, 0x1827f438u, 0xbe50ff8cu, 0x8fb8e511u, 0x29cfeea5u,
    0xdf879e4cu, 0x79f095f8u, 0x48188f65u, 0xee6f84d1u, 0x2bc8ba5fu, 0x8dbfb1ebu,
    0xbc57ab76u, 0x1a20a0c2u, 0x8816eaf2u, 0x2e61e146u, 0x1f89fbdbu, 0xb9fef06fu,
    0x7c59cee1u, 0xda2ec555u, 0xebc6dfc8u, 0x4db1d47cu, 0xbbf9a495u, 0x1d8eaf21u,
    0x2c66b5bcu, 0x8a11be08u, 0x4fb68086u, 0xe9c18b32u, 0xd82991afu, 0x7e5e9a1bu,
    0xefc8763cu, 0x49bf7d88u, 0x78576715u, 0xde206ca1u, 0x1b87522fu, 0xbdf0599bu,
    0x8c184306u, 0x2a6f48b2u, 0xdc27385bu, 0x7a5033efu, 0x4bb82972u, 0xedcf22c6u,
    0x28681c48u, 0x8e1f17fcu, 0xbff70d61u, 0x198006d5u, 0x47abd36eu, 0xe1dcd8dau,
    0xd034c247u, 0x7643c9f3u, 0xb3e4f77du, 0x1593fcc9u, 0x247be654u, 0x820cede0u,
    0x74449d09u, 0xd23396bdu, 0xe3db8c20u, 0x45ac8794u, 0x800bb91au, 0x267cb2aeu,
    0x1794a833u, 0xb1e3a387u, 0x20754fa0u, 0x86024414u, 0xb7ea5e89u, 0x119d553du,
    0xd43a6bb3u, 0x724d6007u, 0x43a57a9au, 0xe5d2712eu, 0x139a01c7u, 0xb5ed0a73u,
    0x840510eeu, 0x22721b5au, 0xe7d525d4u, 0x41a22e60u, 0x704a34fdu, 0xd63d3f49u,
    0xcc1d9f8bu, 0x6a6a943fu, 0x5b828ea2u, 0xfdf58516u, 0x3852bb98u, 0x9e25b02cu,
    0xafcdaab1u, 0x09baa105u, 0xfff2d1ecu, 0x5985da58u, 0x686dc0c5u, 0xce1acb71u,
    0x0bbdf5ffu, 0xadcafe4bu, 0x9c22e4d6u, 0x3a55ef62u, 0xabc30345u, 0x0db408f1u,
    0x3c5c126cu, 0x9a2b19d8u, 0x5f8c2756u, 0xf9fb2ce2u, 0xc813367fu, 0x6e643dcbu,
    0x982c4d22u, 0x3e5b4696u, 0x0fb35c0bu, 0xa9c457bfu, 0x6c636931u, 0xca146285u,
    0xfbfc7818u, 0x5d8b73acu, 0x03a0a617u, 0xa5d7ada3u, 0x943fb73eu, 0x3248bc8au,
    0xf7ef8204u, 0x519889b0u, 0x6070932du, 0xc6079899u, 0x304fe870u, 0x9638e3c4u,
    0xa7d0f959u, 0x01a7f2edu, 0xc400cc63u, 0x6277c7d7u, 0x539fdd4au, 0xf5e8d6feu,
    0x647e3ad9u, 0xc209316du, 0xf3e12bf0u, 0x55962044u, 0x90311ecau, 0x3646157eu,
    0x07ae0fe3u, 0xa1d90457u, 0x579174beu, 0xf1e67f0au, 0xc00e6597u, 0x66796e23u,
    0xa3de50adu, 0x05a95b19u, 0x34414184u, 0x92364a30u
  },
  {
    0x00000000u, 0xccaa009eu, 0x4225077du, 0x8e8f07e3u, 0x844a0efau, 0x48e00e64u,
    0xc66f0987u, 0x0ac50919u, 0xd3e51bb5u, 0x1f4f1b2bu, 0x91c01cc8u, 0x5d6a1c56u,
    0x57af154fu, 0x9b0515d1u, 0x158a1232u, 0xd92012acu, 0x7cbb312bu, 0xb01131b5u,
    0x3e9e3656u, 0xf23436c8u, 0xf8f13fd1u, 0x345b3f4fu, 0xbad438acu, 0x767e3832u,
    0xaf5e2a9eu, 0x63f42a00u, 0xed7b2de3u, 0x21d12d7du, 0x2b142464u, 0xe7be24fau,
    0x69312319u, 0xa59b2387u, 0xf9766256u, 0x35dc62c8u, 0xbb53652bu, 0x77f965b5u,
    0x7d3c6cacu, 0xb1966c32u, 0x3f196bd1u, 0xf3b36b4fu, 0x2a9379e3u, 0xe639797du,
    0x68b67e9eu, 0xa41c7e00u, 0xaed97719u, 0x62737787u, 0xecfc7064u, 0x205670fau,
    0x85cd537du, 0x496753e3u, 0xc7e85400u, 0x0b42549eu, 0x01875d87u, 0xcd2d5d19u,
    0x43a25afau, 0x8f085a64u, 0x562848c8u, 0x9a824856u, 0x140d4fb5u, 0xd8a74f2bu,
    0xd2624632u, 0x1ec846acu, 0x9047414fu, 0x5ced41d1u, 0x299dc2edu, 0xe537c273u,
    0x6bb8c590u, 0xa712c50eu, 0xadd7cc17u, 0x617dcc89u, 0xeff2cb6au, 0x2358cbf4u,
    0xfa78d958u, 0x36d2d9c6u, 0xb85dde25u, 0x74f7debbu, 0x7e32d7a2u, 0xb298d73cu,
    0x3c17d0dfu, 0xf0bdd041u, 0x5526f3c6u, 0x998cf358u, 0x1703f4bbu, 0xdba9f425u,
    0xd16cfd3cu, 0x1dc6fda2u, 0x9349fa41u, 0x5fe3fadfu, 0x86c3e873u, 0x4a69e8edu,
    0xc4e6ef0eu, 0x084cef90u, 0x0289e689u, 0xce23e617u, 0x40ace1f4u, 0x8c06e16au,
    0xd0eba0bbu, 0x1c41a025u, 0x92cea7c6u, 0x5e64a758u, 0x54a1ae41u, 0x980baedfu,
    0x1684a93cu, 0xda2ea9a2u, 0x030ebb0eu, 0xcfa4bb90u, 0x412bbc73u, 0x8d81bcedu,
    0x8744b5f4u, 0x4beeb56au, 0xc561b289u, 0x09cbb217u, 0xac509190u, 0x60fa910eu,
    0xee7596edu, 0x22df9673u, 0x281a9f6au, 0xe4b09ff4u, 0x6a3f9817u, 0xa6959889u,
    0x7fb58a25u, 0xb31f8abbu, 0x3d908d58u, 0xf13a8dc6u, 0xfbff84dfu, 0x37558441u,
    0xb9da83a2u, 0x7570833cu, 0x533b85dau, 0x9f918544u, 0x111e82a7u, 0xddb48239u,
    0xd7718b20u, 0x1bdb8bbeu, 0x95548c5du, 0x59fe8cc3u, 0x80de9e6fu, 0x4c749ef1u,
    0xc2fb9912u, 0x0e51998cu, 0x04949095u, 0xc83e900bu, 0x46b197e8u, 0x8a1b9776u,
    0x2f80b4f1u, 0xe32ab46fu, 0x6da5b38cu, 0xa10fb312u, 0xabcaba0bu, 0x6760ba95u,
    0xe9efbd76u, 0x2545bde8u, 0xfc65af44u, 0x30cfafdau, 0xbe40a839u, 0x72eaa8a7u,
    0x782fa1beu, 0xb485a120u, 0x3a0aa6c3u, 0xf6a0a65du, 0xaa4de78cu, 0x66e7e712u,
    0xe868e0f1u, 0x24c2e06fu, 0x2e07e976u, 0xe2ade9e8u, 0x6c22ee0bu, 0xa088ee95u,
    0x79a8fc39u, 0xb502fca7u, 0x3b8dfb44u, 0xf727fbdau, 0xfde2f2c3u, 0x3148f25du,
    0xbfc7f5beu, 0x736df520u, 0xd6f6d6a7u, 0x1a5cd639u, 0x94d3d1dau, 0x5879d144u,
    0x52bcd85du, 0x9e16d8c3u, 0x1099df20u, 0xdc33dfbeu, 0x0513cd12u, 0xc9b9cd8cu,
    0x4736ca6fu, 0x8b9ccaf1u, 0x8159c3e8u, 0x4df3c376u, 0xc37cc495u, 0x0fd6c40bu,
    0x7aa64737u, 0xb60c47a9u, 0x3883404au, 0xf42940d4u, 0xfeec49cdu, 0x32464953u,
    0xbcc94eb0u, 0x70634e2eu, 0xa9435c82u, 0x65e95c1cu, 0xeb665bffu, 0x27cc5b61u,
    0x2d095278u, 0xe1a352e6u, 0x6f2c5505u, 0xa386559bu, 0x061d761cu, 0xcab77682u,
    0x44387161u, 0x889271ffu, 0x825778e6u, 0x4efd7878u, 0xc0727f9bu, 0x0cd87f05u,
    0xd5f86da9u, 0x19526d37u, 0x97dd6ad4u, 0x5b776a4au, 0x51b26353u, 0x9d1863cdu,
    0x1397642eu, 0xdf3d64b0u, 0x83d02561u, 0x4f7a25ffu, 0xc1f5221cu, 0x0d5f2282u,
    0x079a2b9bu, 0xcb302b05u, 0x45bf2ce6u, 0x89152c78u, 0x50353ed4u, 0x9c9f3e4au,
    0x121039a9u, 0xdeba3937u, 0xd47f302eu, 0x18d530b0u, 0x965a3753u, 0x5af037cdu,
    0xff6b144au, 0x33c114d4u, 0xbd4e1337u, 0x71e413a9u, 0x7b211ab0u, 0xb78b1a2eu,
    0x39041dcdu, 0xf5ae1d53u, 0x2c8e0fffu, 0xe0240f61u, 0x6eab0882u, 0xa201081cu,
    0xa8c40105u, 0x646e019bu, 0xeae10678u, 0x264b06e6u
  }
};

#if defined(__ARM_FEATURE_CRC32) && defined(__aarch64__) && defined(__ORDER_LITTLE_ENDIAN__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
# include <arm_acle.h>
# define SP_Z_CRC_LANE 8192
/* The product of two polynomials modulo the CRC's, bits reversed as in the
   CRC: 1 << 31 is x^0. */
static uint32_t sp_zlib_crc_mul(uint32_t a, uint32_t b) {
  uint32_t r = 0;
  for (; a; a <<= 1) {
    if (a & 0x80000000u) r ^= b;
    b = b & 1 ? 0xedb88320u ^ (b >> 1) : b >> 1;
  }
  return r;
}

/* The CPU's own CRC-32 instruction. It takes a word each cycle and answers
   three cycles later, so long input goes through in three lanes, joined by
   x^(8 * lane) and x^(16 * lane). */
static uint32_t sp_zlib_crc32_cpu(uint32_t crc, const unsigned char *p, size_t n) {
  uint64_t a, b, c;
  while (n >= 3 * SP_Z_CRC_LANE) {
    uint32_t crc1 = 0, crc2 = 0;
    for (size_t i = 0; i < SP_Z_CRC_LANE; i += 8) {
      memcpy(&a, p + i, 8);
      memcpy(&b, p + SP_Z_CRC_LANE + i, 8);
      memcpy(&c, p + 2 * SP_Z_CRC_LANE + i, 8);
      crc = __crc32d(crc, a);
      crc1 = __crc32d(crc1, b);
      crc2 = __crc32d(crc2, c);
    }
    crc = sp_zlib_crc_mul(0x30362f1au, crc) ^ sp_zlib_crc_mul(0x83852d0fu, crc1) ^ crc2;
    p += 3 * SP_Z_CRC_LANE;
    n -= 3 * SP_Z_CRC_LANE;
  }
  for (; n >= 8; p += 8, n -= 8) {
    memcpy(&a, p, 8);
    crc = __crc32d(crc, a);
  }
  while (n--) crc = __crc32b(crc, *p++);
  return crc;
}
# define SP_Z_CRC_CPU 1
#else
# define SP_Z_CRC_CPU 0
#endif

static uint32_t sp_zlib_crc32(uint32_t crc, const unsigned char *p, size_t n) {
#if SP_Z_CRC_CPU
  return ~sp_zlib_crc32_cpu(~crc, p, n);
#else
  const uint32_t (*t)[256] = sp_zlib_crc_table;
  crc = ~crc;
  while (n >= 8) {
    /* The two words are put together a byte at a time, low byte first: the
       same value on either byte order, and a plain load where the order
       is already that one. */
    uint32_t a = crc ^ ((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
    uint32_t b = (uint32_t)p[4] | (uint32_t)p[5] << 8 | (uint32_t)p[6] << 16 | (uint32_t)p[7] << 24;
    crc = t[7][a & 0xff] ^ t[6][(a >> 8) & 0xff] ^ t[5][(a >> 16) & 0xff] ^ t[4][a >> 24] ^
          t[3][b & 0xff] ^ t[2][(b >> 8) & 0xff] ^ t[1][(b >> 16) & 0xff] ^ t[0][b >> 24];
    p += 8;
    n -= 8;
  }
  while (n--) crc = t[0][(crc ^ *p++) & 0xff] ^ (crc >> 8);
  return ~crc;
#endif
}

#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
# define SP_Z_LITTLE_ENDIAN 1
# define SP_Z_BIG_ENDIAN    0
#elif defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
# define SP_Z_LITTLE_ENDIAN 0
# define SP_Z_BIG_ENDIAN    1
#elif defined(__x86_64__) || defined(__i386__) || defined(__aarch64__) || defined(_M_X64) || defined(_M_IX86) || defined(_M_ARM64)
# define SP_Z_LITTLE_ENDIAN 1
# define SP_Z_BIG_ENDIAN    0
#else
# define SP_Z_LITTLE_ENDIAN 0
# define SP_Z_BIG_ENDIAN    0
#endif

static SP_INLINE uint64_t sp_zlib_load_le64(const unsigned char *p) {
#if SP_Z_LITTLE_ENDIAN
  uint64_t v;
  memcpy(&v, p, 8);
  return v;
#else
  return (uint64_t)p[0]       | ((uint64_t)p[1] << 8)  |
         ((uint64_t)p[2] << 16) | ((uint64_t)p[3] << 24) |
         ((uint64_t)p[4] << 32) | ((uint64_t)p[5] << 40) |
         ((uint64_t)p[6] << 48) | ((uint64_t)p[7] << 56);
#endif
}

static uint32_t sp_zlib_adler32(uint32_t adler, const unsigned char *p, size_t n) {
  uint32_t a = adler & 0xffff, b = (adler >> 16) & 0xffff;
  /* 5552 is the largest run of bytes that cannot overflow b before the
     modulo, which is why the loop is chunked rather than reducing per byte.
     Process 16 bytes per iteration: defer the per-lane weight multiply to
     once per 5552-byte chunk so the inner 16-byte loop has no serial
     dependency chain and auto-vectorizes cleanly. */
  while (n) {
    size_t k = n < 5552 ? n : 5552;
    n -= k;
    size_t blocks = k >> 4;
    k &= 15;
    if (blocks) {
      uint32_t c[16] = {0};
      for (size_t i = 0; i < blocks; i++) {
        b += a << 4;
        uint32_t s = 0;
        for (int j = 0; j < 16; j++) {
          uint32_t v = p[j];
          s += v;
          c[j] += v;
        }
        a += s;
        p += 16;
      }
      for (int j = 0; j < 16; j++) b += c[j] * (uint32_t)(16 - j);
    }
    while (k--) { a += *p++; b += a; }
    a %= 65521; b %= 65521;
  }
  return (b << 16) | a;
}

static SP_INLINE void sp_zlib_store_le64(unsigned char *p, uint64_t v) {
#if SP_Z_LITTLE_ENDIAN
  memcpy(p, &v, 8);
#else
  for (int i = 0; i < 8; i++) p[i] = (unsigned char)(v >> (8 * i));
#endif
}

/* Two bytes, only to compare them with two others. */
static SP_INLINE uint16_t sp_zlib_load_2(const unsigned char *p) {
  uint16_t v;
  memcpy(&v, p, 2);
  return v;
}

/* -------------------------------------------------------------- output sink */

typedef struct { unsigned char *p; size_t len, cap; int err; } sp_zlib_out;

static SP_NOINLINE int sp_zlib_out_grow(sp_zlib_out *o, size_t extra) {
  if (o->err) return 0;
  size_t cap = o->cap ? o->cap : 4096;
  while (cap < o->len + extra) {
    if (cap > (SIZE_MAX >> 8)) { o->err = 1; return 0; }   /* refuse to spiral (`1 << 40` is 0 in a 32-bit size_t) */
    cap *= 2;
  }
  unsigned char *np = (unsigned char *)realloc(o->p, cap);
  if (!np) { o->err = 1; return 0; }
  o->p = np; o->cap = cap;
  return 1;
}

static SP_INLINE int sp_zlib_out_reserve(sp_zlib_out *o, size_t extra) {
  if (SP_LIKELY(!o->err && extra <= o->cap - o->len)) return 1;
  return sp_zlib_out_grow(o, extra);
}

static SP_INLINE void sp_zlib_out_byte(sp_zlib_out *o, unsigned char c) {
  if (SP_UNLIKELY(!sp_zlib_out_reserve(o, 1))) return;
  o->p[o->len++] = c;
}

static void sp_zlib_out_write(sp_zlib_out *o, const unsigned char *src, size_t n) {
  if (!n || !sp_zlib_out_reserve(o, n)) return;
  memcpy(o->p + o->len, src, n);
  o->len += n;
}

/* An LZ77 back-reference may overlap its own output (`dist` 1 repeats one
   byte `len` times). Non-overlapping copies use memcpy, dist == 1 uses
   memset, and small overlaps copy `dist` bytes then double with
   non-overlapping memcpy until `len` bytes are written. */
static void sp_zlib_out_repeat(sp_zlib_out *o, size_t dist, size_t len) {
  if (SP_UNLIKELY(dist == 0 || dist > o->len)) { o->err = 1; return; }
  if (SP_UNLIKELY(!sp_zlib_out_reserve(o, len))) return;
  unsigned char *dst = o->p + o->len;
  const unsigned char *src = dst - dist;
  if (dist >= len) {
    memcpy(dst, src, len);
  } else if (dist == 1) {
    memset(dst, *src, len);
  } else {
    memcpy(dst, src, dist);
    size_t copied = dist;
    while (copied < len) {
      size_t chunk = copied;
      if (chunk > len - copied) chunk = len - copied;
      memcpy(dst + copied, dst, chunk);
      copied += chunk;
    }
  }
  o->len += len;
}

/* ------------------------------------------------------------- bit reader */

typedef struct {
  const unsigned char *src;
  size_t len, pos;
  uint64_t bitbuf;
  int bitcnt;
  int err;
  int eof;
} sp_zlib_in;

/* Refill bitbuf up to 56..63 bits while preserving the invariant that all
   bits at positions >= bitcnt are zero and bitcnt <= 63. */
static SP_INLINE void sp_zlib_in_refill(sp_zlib_in *s) {
  if (SP_LIKELY(s->pos + 8 <= s->len)) {
    uint64_t w = sp_zlib_load_le64(s->src + s->pos);
    size_t adv = (size_t)((63 - s->bitcnt) >> 3);
    w &= ((uint64_t)1 << (adv << 3)) - 1;
    s->bitbuf |= w << s->bitcnt;
    s->pos += adv;
    s->bitcnt += (int)(adv << 3);
  } else {
    while (s->bitcnt < 56 && s->pos < s->len) {
      s->bitbuf |= (uint64_t)s->src[s->pos++] << s->bitcnt;
      s->bitcnt += 8;
    }
  }
}

/* Discard unread padding bits in the current byte and return whole lookahead
   bytes still buffered in bitbuf back to `pos`. */
static SP_INLINE void sp_zlib_in_align(sp_zlib_in *s) {
  s->pos -= (size_t)(s->bitcnt >> 3);
  s->bitbuf = 0;
  s->bitcnt = 0;
}

/* DEFLATE packs bits low-order first within each byte. -1 means the stream
   ended mid-code, which is a truncated input rather than a malformed one:
   `eof` is set for it, and only an inflate in pieces tells them apart. */
static SP_INLINE int sp_zlib_in_bits(sp_zlib_in *s, int need) {
  if (SP_UNLIKELY(s->bitcnt < need)) {
    sp_zlib_in_refill(s);
    if (SP_UNLIKELY(s->bitcnt < need)) { s->err = 1; s->eof = 1; return -1; }
  }
  int v = (int)(s->bitbuf & (((uint64_t)1 << need) - 1));
  s->bitbuf >>= need;
  s->bitcnt -= need;
  return v;
}

/* ------------------------------------------------------------ Huffman codes */

#define SP_Z_FAST_BITS 9
#define SP_Z_FAST_SIZE (1 << SP_Z_FAST_BITS)
#define SP_Z_FAST_MASK (SP_Z_FAST_SIZE - 1)

/* Canonical Huffman with a 9-bit primary lookup table (`fast` packs
   `(len << 12) | sym`, 0 for codes longer than 9 bits or unused entries).
   Long codes and truncated-at-EOF codes fall back to the canonical walk over
   `counts` and `symbols`. */
typedef struct {
  int counts[16];
  int symbols[288];
  uint16_t fast[SP_Z_FAST_SIZE];
} sp_zlib_huff;

static int sp_zlib_huff_build(sp_zlib_huff *h, const unsigned char *lengths, int n) {
  for (int i = 0; i < 16; i++) h->counts[i] = 0;
  memset(h->fast, 0, sizeof(h->fast));
  for (int i = 0; i < n; i++) h->counts[lengths[i]]++;
  if (h->counts[0] == n) return 0;   /* no codes at all: caller decides */
  /* Reject an over-subscribed set: more codes at some length than the tree
     can hold. An incomplete set is legal (a single distance code is), so only
     the over-subscribed direction is an error. */
  int left = 1;
  for (int l = 1; l < 16; l++) {
    left <<= 1;
    left -= h->counts[l];
    if (left < 0) return -1;
  }
  int offs[16];
  offs[1] = 0;
  for (int l = 1; l < 15; l++) offs[l + 1] = offs[l] + h->counts[l];
  for (int i = 0; i < n; i++)
    if (lengths[i]) h->symbols[offs[lengths[i]]++] = i;

  /* Populate the 9-bit LSB-first primary lookup table for codes of length
     1..SP_Z_FAST_BITS. */
  int code = 0, idx = 0;
  for (int l = 1; l <= SP_Z_FAST_BITS; l++) {
    int count = h->counts[l];
    int step = 1 << l;
    for (int k = 0; k < count; k++) {
      int sym = h->symbols[idx++];
      int rev = 0, tmp = code;
      for (int b = 0; b < l; b++) { rev = (rev << 1) | (tmp & 1); tmp >>= 1; }
      uint16_t entry = (uint16_t)((l << 12) | sym);
      for (int fill = rev; fill < SP_Z_FAST_SIZE; fill += step)
        h->fast[fill] = entry;
      code++;
    }
    code <<= 1;
  }
  return 0;
}

static SP_NOINLINE int sp_zlib_huff_decode_slow(sp_zlib_in *s, const sp_zlib_huff *h) {
  int code = 0, first = 0, index = 0;
  for (int l = 1; l < 16; l++) {
    int b = sp_zlib_in_bits(s, 1);
    if (b < 0) return -1;
    code |= b;
    int count = h->counts[l];
    if (code - first < count) return h->symbols[index + (code - first)];
    index += count;
    first += count;
    first <<= 1;
    code <<= 1;
  }
  s->err = 1;
  return -1;
}

static SP_INLINE int sp_zlib_huff_decode(sp_zlib_in *s, const sp_zlib_huff *h) {
  if (SP_UNLIKELY(s->bitcnt < SP_Z_FAST_BITS)) sp_zlib_in_refill(s);
  uint16_t e = h->fast[s->bitbuf & SP_Z_FAST_MASK];
  if (SP_LIKELY(e != 0)) {
    int l = e >> 12;
    if (SP_LIKELY(l <= s->bitcnt)) {
      s->bitbuf >>= l;
      s->bitcnt -= l;
      return e & 0xfff;
    }
  }
  return sp_zlib_huff_decode_slow(s, h);
}

/* ------------------------------------------------------------ length tables */

static const unsigned short SP_Z_LEN_BASE[29] = {
  3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59,
  67, 83, 99, 115, 131, 163, 195, 227, 258
};
static const unsigned char SP_Z_LEN_EXTRA[29] = {
  0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3,
  4, 4, 4, 4, 5, 5, 5, 5, 0
};
static const unsigned short SP_Z_DIST_BASE[30] = {
  1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513,
  769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
};
static const unsigned char SP_Z_DIST_EXTRA[30] = {
  0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8,
  9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

/* --------------------------------------------------------------- inflate */

static int sp_zlib_block_stored(sp_zlib_in *s, sp_zlib_out *o) {
  sp_zlib_in_align(s);                        /* stored blocks start byte-aligned */
  if (s->pos + 4 > s->len) { s->err = 1; return -1; }
  unsigned len  = (unsigned)s->src[s->pos] | ((unsigned)s->src[s->pos + 1] << 8);
  unsigned nlen = (unsigned)s->src[s->pos + 2] | ((unsigned)s->src[s->pos + 3] << 8);
  s->pos += 4;
  if ((len ^ 0xffff) != nlen) { s->err = 1; return -1; }
  if (s->pos + len > s->len) { s->err = 1; return -1; }
  if (len) sp_zlib_out_write(o, s->src + s->pos, len);
  s->pos += len;
  return o->err ? -1 : 0;
}

/* One literal, or one match with its length and distance: 1 at the end of
   the block. Nothing is written for a match the input ends in the middle
   of. Inlined into both of its calls. */
static SP_INLINE int sp_zlib_block_code(sp_zlib_in *s, sp_zlib_out *o,
                                        const sp_zlib_huff *lit, const sp_zlib_huff *dist) {
  int sym = sp_zlib_huff_decode(s, lit);
  if (SP_UNLIKELY(sym < 0)) return -1;
  if (sym < 256) { sp_zlib_out_byte(o, (unsigned char)sym); return SP_UNLIKELY(o->err) ? -1 : 0; }
  if (SP_UNLIKELY(sym == 256)) return 1;          /* end of block */
  sym -= 257;
  if (SP_UNLIKELY(sym >= 29)) { s->err = 1; return -1; }
  size_t len = (size_t)SP_Z_LEN_BASE[sym];
  int eb = SP_Z_LEN_EXTRA[sym];
  if (eb) {
    int extra = sp_zlib_in_bits(s, eb);
    if (SP_UNLIKELY(extra < 0)) return -1;
    len += (size_t)extra;
  }
  int dsym = sp_zlib_huff_decode(s, dist);
  if (SP_UNLIKELY(dsym < 0)) return -1;
  if (SP_UNLIKELY(dsym >= 30)) { s->err = 1; return -1; }
  size_t d = (size_t)SP_Z_DIST_BASE[dsym];
  int deb = SP_Z_DIST_EXTRA[dsym];
  if (deb) {
    int dextra = sp_zlib_in_bits(s, deb);
    if (SP_UNLIKELY(dextra < 0)) return -1;
    d += (size_t)dextra;
  }
  if (SP_UNLIKELY(d > o->len)) { s->err = 1; return -1; }      /* before the start of the output */
  sp_zlib_out_repeat(o, d, len);
  return SP_UNLIKELY(o->err) ? -1 : 0;
}

static int sp_zlib_block_codes(sp_zlib_in *s, sp_zlib_out *o,
                            const sp_zlib_huff *lit, const sp_zlib_huff *dist) {
  for (;;) {
    int rc = sp_zlib_block_code(s, o, lit, dist);
    if (rc) return rc < 0 ? -1 : 0;
  }
}

static sp_zlib_huff sp_zlib_fixed_lit;
static sp_zlib_huff sp_zlib_fixed_dist;
static int sp_zlib_fixed_state = 0;   /* 0 uninit, 1 building, 2 ready */

static SP_NOINLINE void sp_zlib_fixed_init(void) {
  int expected = 0;
  if (SP_ATOMIC_CAS(&sp_zlib_fixed_state, &expected, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
    unsigned char l[288], d[30];
    int i = 0;
    for (; i < 144; i++) l[i] = 8;
    for (; i < 256; i++) l[i] = 9;
    for (; i < 280; i++) l[i] = 7;
    for (; i < 288; i++) l[i] = 8;
    for (i = 0; i < 30; i++) d[i] = 5;
    sp_zlib_huff_build(&sp_zlib_fixed_lit, l, 288);
    sp_zlib_huff_build(&sp_zlib_fixed_dist, d, 30);
    SP_ATOMIC_STORE(&sp_zlib_fixed_state, 2, __ATOMIC_RELEASE);
  } else {
    while (SP_ATOMIC_LOAD(&sp_zlib_fixed_state, __ATOMIC_ACQUIRE) != 2)
      SP_CPU_RELAX();
  }
}

static SP_INLINE void sp_zlib_fixed_tables(const sp_zlib_huff **lit, const sp_zlib_huff **dist) {
  if (SP_UNLIKELY(SP_ATOMIC_LOAD(&sp_zlib_fixed_state, __ATOMIC_ACQUIRE) != 2))
    sp_zlib_fixed_init();
  *lit = &sp_zlib_fixed_lit;
  *dist = &sp_zlib_fixed_dist;
}

/* The order the dynamic-block header lists code-length code lengths in. */
static const unsigned char SP_Z_CLEN_ORDER[19] = {
  16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
};

/* The two codes of a dynamic block, read from its header. */
static int sp_zlib_dynamic_tables(sp_zlib_in *s, sp_zlib_huff *lit, sp_zlib_huff *dist) {
  int hlit  = sp_zlib_in_bits(s, 5); if (hlit  < 0) return -1;
  int hdist = sp_zlib_in_bits(s, 5); if (hdist < 0) return -1;
  int hclen = sp_zlib_in_bits(s, 4); if (hclen < 0) return -1;
  int nlen = hlit + 257, ndist = hdist + 1, ncode = hclen + 4;
  if (nlen > 286 || ndist > 30) { s->err = 1; return -1; }

  unsigned char clens[19];
  memset(clens, 0, sizeof clens);
  for (int i = 0; i < ncode; i++) {
    int v = sp_zlib_in_bits(s, 3);
    if (v < 0) return -1;
    clens[SP_Z_CLEN_ORDER[i]] = (unsigned char)v;
  }
  sp_zlib_huff clh;
  if (sp_zlib_huff_build(&clh, clens, 19) < 0) { s->err = 1; return -1; }

  unsigned char lengths[288 + 30];
  memset(lengths, 0, sizeof lengths);
  int n = 0;
  while (n < nlen + ndist) {
    int sym = sp_zlib_huff_decode(s, &clh);
    if (sym < 0) return -1;
    if (sym < 16) { lengths[n++] = (unsigned char)sym; continue; }
    int rep = 0;
    unsigned char val = 0;
    if (sym == 16) {
      if (n == 0) { s->err = 1; return -1; }   /* nothing to repeat */
      val = lengths[n - 1];
      int e = sp_zlib_in_bits(s, 2); if (e < 0) return -1;
      rep = 3 + e;
    }
    else if (sym == 17) { int e = sp_zlib_in_bits(s, 3); if (e < 0) return -1; rep = 3 + e; }
    else                { int e = sp_zlib_in_bits(s, 7); if (e < 0) return -1; rep = 11 + e; }
    if (n + rep > nlen + ndist) { s->err = 1; return -1; }
    while (rep--) lengths[n++] = val;
  }
  if (lengths[256] == 0) { s->err = 1; return -1; }   /* no end-of-block code */

  if (sp_zlib_huff_build(lit, lengths, nlen) < 0) { s->err = 1; return -1; }
  if (sp_zlib_huff_build(dist, lengths + nlen, ndist) < 0) { s->err = 1; return -1; }
  return 0;
}

static int sp_zlib_block_dynamic(sp_zlib_in *s, sp_zlib_out *o) {
  sp_zlib_huff lit, dist;
  if (sp_zlib_dynamic_tables(s, &lit, &dist) < 0) return -1;
  return sp_zlib_block_codes(s, o, &lit, &dist);
}

static int sp_zlib_inflate_raw(sp_zlib_in *s, sp_zlib_out *o) {
  for (;;) {
    int final = sp_zlib_in_bits(s, 1); if (final < 0) return -1;
    int type  = sp_zlib_in_bits(s, 2); if (type  < 0) return -1;
    int rc;
    if (type == 0) rc = sp_zlib_block_stored(s, o);
    else if (type == 1) {
      const sp_zlib_huff *lit, *dist;
      sp_zlib_fixed_tables(&lit, &dist);
      rc = sp_zlib_block_codes(s, o, lit, dist);
    }
    else if (type == 2) rc = sp_zlib_block_dynamic(s, o);
    else { s->err = 1; return -1; }
    if (rc < 0) return -1;
    if (final) return 0;
  }
}

/* ------------------------------------------------------------- the wrappers */

/* window_bits, spelled as zlib spells it: 8..15 a zlib stream, negative raw
   deflate, +16 gzip, +32 accept either. */
#define SP_Z_RAW  0
#define SP_Z_ZLIB 1
#define SP_Z_GZIP 2
#define SP_Z_AUTO 3

static int sp_zlib_wrap_kind(int window_bits) {
  if (window_bits < 0) return SP_Z_RAW;
  if (window_bits >= 40) return SP_Z_AUTO;
  if (window_bits >= 24) return SP_Z_GZIP;
  return SP_Z_ZLIB;
}

static SP_TLS const char *sp_zlib_err = NULL;
static SP_TLS int sp_zlib_code = 0;   /* last zlib error code, 0 for none */

const char *sp_zlib_last_error(void) { return sp_zlib_err ? sp_zlib_err : ""; }
sp_int sp_zlib_last_code(void) { return sp_zlib_code; }

/* How much of its input the last sp_zlib_inflate that gave an answer took,
   the trailer included. Read right after the call. */
static SP_TLS size_t sp_zlib_used = 0;

sp_int sp_zlib_inflate_used(void) { return (sp_int)sp_zlib_used; }

/* Skip a gzip header, answering the offset of the deflate data or -1. */
static long sp_zlib_gzip_header(const unsigned char *p, size_t n) {
  if (n < 10 || p[0] != 0x1f || p[1] != 0x8b || p[2] != 8) return -1;
  unsigned flg = p[3];
  size_t i = 10;
  if (flg & 4) {                                    /* FEXTRA */
    if (i + 2 > n) return -1;
    size_t xlen = (size_t)p[i] | ((size_t)p[i + 1] << 8);
    i += 2 + xlen;
    if (i > n) return -1;
  }
  if (flg & 8)  { while (i < n && p[i]) i++; if (i >= n) return -1; i++; }   /* FNAME */
  if (flg & 16) { while (i < n && p[i]) i++; if (i >= n) return -1; i++; }   /* FCOMMENT */
  if (flg & 2)  { i += 2; if (i > n) return -1; }   /* FHCRC */
  return (long)i;
}

/* The codes of a gzip member's own errors, which zlib has no number for:
   inflate_member in zlib.rb gives each its class under Zlib::GzipFile, and
   raw_inflate the error of libz. SP_Z_GZ_ERROR is an input that ends early. */
enum { SP_Z_GZ_ERROR = -101, SP_Z_GZ_NO_FOOTER = -102, SP_Z_GZ_CRC = -103, SP_Z_GZ_LENGTH = -104,
       SP_Z_GZ_MAGIC = -105, SP_Z_GZ_METHOD = -106, SP_Z_GZ_FOOTER = -107 };

/* Zlib.inflate / Zlib::Inflate#inflate. Returns NULL on a malformed stream;
   the Ruby side turns that into Zlib::DataError with sp_zlib_last_error. */
const char *sp_zlib_inflate(const char *src, sp_int window_bits) {SP_GC_ROOT_STR(src);
  sp_zlib_err = NULL;
  sp_zlib_code = 0;
  size_t n = src ? sp_str_byte_len(src) : 0;
  const unsigned char *p = (const unsigned char *)src;
  int kind = sp_zlib_wrap_kind((int)window_bits);
  size_t off = 0;
  uint32_t want = 0;
  int check = 0;   /* 0 none, 1 adler32, 2 crc32 */

  if (kind == SP_Z_AUTO) {
    if (n >= 2 && p[0] == 0x1f && p[1] == 0x8b) kind = SP_Z_GZIP;
    else kind = SP_Z_ZLIB;
  }
  if (kind == SP_Z_ZLIB) {
    /* CMF/FLG: need both header bytes, then check the multiple-of-31 checksum
       and deflate compression method (8), matching zlib's inflate header checks. */
    if (n < 2) {
      sp_zlib_err = "buffer error";
      sp_zlib_code = -5;
      return NULL;
    }
    if (((p[0] << 8) | p[1]) % 31 != 0) {
      sp_zlib_err = "incorrect header check";
      return NULL;
    }
    if ((p[0] & 0x0f) != 8) {
      sp_zlib_err = "unknown compression method";
      return NULL;
    }
    if (p[1] & 0x20) { sp_zlib_err = "preset dictionary not supported"; return NULL; }
    off = 2;
    check = 1;
  }
  else if (kind == SP_Z_GZIP) {
    long h = sp_zlib_gzip_header(p, n);
    if (h < 0) {
      sp_zlib_code = SP_Z_GZ_ERROR;
      if (n < 10) sp_zlib_err = "unexpected end of string";
      else if (p[0] != 0x1f || p[1] != 0x8b) { sp_zlib_err = "not in gzip format"; sp_zlib_code = SP_Z_GZ_MAGIC; }
      else if (p[2] != 8) {
        static SP_TLS char msg[48];   /* (the error outlives the call) */
        snprintf(msg, sizeof msg, "unsupported compression method %u", (unsigned)p[2]);
        sp_zlib_err = msg;
        sp_zlib_code = SP_Z_GZ_METHOD;
      }
      else sp_zlib_err = "unexpected end of string";
      return NULL;
    }
    off = (size_t)h;
    check = 2;
  }

  sp_zlib_in s;
  s.src = p + off; s.len = n - off; s.pos = 0;
  s.bitbuf = 0; s.bitcnt = 0; s.err = 0; s.eof = 0;
  sp_zlib_out o;
  o.p = NULL; o.len = 0; o.cap = 0; o.err = 0;

  if (sp_zlib_inflate_raw(&s, &o) < 0) {
    free(o.p);
    if (o.err) {
      sp_zlib_err = "out of memory";
      sp_zlib_code = -4;
    } else if (s.eof) {
      sp_zlib_err = check == 2 ? "unexpected end of file" : "buffer error";
      sp_zlib_code = check == 2 ? SP_Z_GZ_ERROR : -5;
    } else {
      sp_zlib_err = "invalid or incomplete deflate data";
    }
    return NULL;
  }
  /* The trailer follows the last deflate block, at the byte the inflate
     stopped on (the whole bytes its bit buffer read ahead are not yet
     used); bytes after the trailer are ignored, as CRuby's inflate ignores
     them. A missing or truncated trailer is a BufError, or an error of GzipFile. */
  {
    size_t t = off + s.pos - (size_t)(s.bitcnt / 8);
    sp_zlib_used = t + (check == 1 ? 4 : check == 2 ? 8 : 0);
    if (check == 1) {
      if (n < t + 4) {
        free(o.p); sp_zlib_err = "buffer error"; sp_zlib_code = -5; return NULL;
      }
      want = ((uint32_t)p[t] << 24) | ((uint32_t)p[t + 1] << 16) | ((uint32_t)p[t + 2] << 8) | (uint32_t)p[t + 3];
    } else if (check == 2) {
      if (n < t + 8) {
        free(o.p);
        sp_zlib_err = n <= t ? "footer is not found" : "unexpected end of string";
        sp_zlib_code = n <= t ? SP_Z_GZ_NO_FOOTER : SP_Z_GZ_FOOTER;
        return NULL;
      }
      want = (uint32_t)p[t] | ((uint32_t)p[t + 1] << 8) | ((uint32_t)p[t + 2] << 16) | ((uint32_t)p[t + 3] << 24);
      uint32_t want_len = (uint32_t)p[t + 4] | ((uint32_t)p[t + 5] << 8) | ((uint32_t)p[t + 6] << 16) | ((uint32_t)p[t + 7] << 24);
      if (sp_zlib_crc32(0, o.p, o.len) != want) {
        free(o.p); sp_zlib_err = "invalid compressed data -- crc error"; sp_zlib_code = SP_Z_GZ_CRC; return NULL;
      }
      if ((uint32_t)(o.len & 0xffffffffu) != want_len) {
        free(o.p); sp_zlib_err = "invalid compressed data -- length error"; sp_zlib_code = SP_Z_GZ_LENGTH; return NULL;
      }
      check = 0;
    }
  }
  if (check == 1 && sp_zlib_adler32(1, o.p, o.len) != want) {
    free(o.p); sp_zlib_err = "incorrect data check"; return NULL;
  }

  char *r = sp_str_alloc_raw(o.len + 1);
  if (o.len) memcpy(r, o.p, o.len);
  r[o.len] = 0;
  sp_str_set_len(r, o.len);
  sp_str_mark_binary(r);
  free(o.p);
  return r;
}

/* --------------------------------------------------------------- deflate */

/* Bit writer, low-order first, matching the reader above. */
typedef struct { sp_zlib_out *o; uint64_t buf; int cnt; } sp_zlib_bw;

/* Appends value as nbits bits, 32 at most; value has no bit set above
   them. Fewer than 32 bits wait in the buffer between calls, so a whole
   match fits in one call, and whole bytes leave four at a time behind one
   reserve. */
static void sp_zlib_bw_put(sp_zlib_bw *w, uint64_t value, int nbits) {
  w->buf |= value << w->cnt;
  w->cnt += nbits;
  if (w->cnt >= 32) {
    sp_zlib_out *o = w->o;
    if (sp_zlib_out_reserve(o, 4)) {
      o->p[o->len]     = (unsigned char)w->buf;
      o->p[o->len + 1] = (unsigned char)(w->buf >> 8);
      o->p[o->len + 2] = (unsigned char)(w->buf >> 16);
      o->p[o->len + 3] = (unsigned char)(w->buf >> 24);
      o->len += 4;
    }
    w->buf >>= 32;
    w->cnt -= 32;
  }
}

/* Writes out the bits still waiting, the last byte padded with zeros. */
static void sp_zlib_bw_flush(sp_zlib_bw *w) {
  while (w->cnt > 0) {
    sp_zlib_out_byte(w->o, (unsigned char)(w->buf & 0xff));
    w->buf >>= 8;
    w->cnt -= 8;
  }
  w->buf = 0; w->cnt = 0;
}

/* The fixed literal/length code of RFC 1951 3.2.6, one entry per symbol:
   the length of the code in the top four bits, and below them the code
   with its bits in reverse order, because Huffman codes go out
   most-significant bit first, the one place DEFLATE reverses its own bit
   order.
     symbols   0-143: 8 bits, codes 0x30-0xbf
     symbols 144-255: 9 bits, codes 0x190-0x1ff
     symbols 256-279: 7 bits, codes 0x00-0x17
     symbols 280-287: 8 bits, codes 0xc0-0xc7
   Constants, not filled in on first use, for the reason the CRC rows give. */
static const unsigned short sp_zlib_fixed_lit_code[288] = {
  0x800c, 0x808c, 0x804c, 0x80cc, 0x802c, 0x80ac, 0x806c, 0x80ec, 0x801c, 0x809c,
  0x805c, 0x80dc, 0x803c, 0x80bc, 0x807c, 0x80fc, 0x8002, 0x8082, 0x8042, 0x80c2,
  0x8022, 0x80a2, 0x8062, 0x80e2, 0x8012, 0x8092, 0x8052, 0x80d2, 0x8032, 0x80b2,
  0x8072, 0x80f2, 0x800a, 0x808a, 0x804a, 0x80ca, 0x802a, 0x80aa, 0x806a, 0x80ea,
  0x801a, 0x809a, 0x805a, 0x80da, 0x803a, 0x80ba, 0x807a, 0x80fa, 0x8006, 0x8086,
  0x8046, 0x80c6, 0x8026, 0x80a6, 0x8066, 0x80e6, 0x8016, 0x8096, 0x8056, 0x80d6,
  0x8036, 0x80b6, 0x8076, 0x80f6, 0x800e, 0x808e, 0x804e, 0x80ce, 0x802e, 0x80ae,
  0x806e, 0x80ee, 0x801e, 0x809e, 0x805e, 0x80de, 0x803e, 0x80be, 0x807e, 0x80fe,
  0x8001, 0x8081, 0x8041, 0x80c1, 0x8021, 0x80a1, 0x8061, 0x80e1, 0x8011, 0x8091,
  0x8051, 0x80d1, 0x8031, 0x80b1, 0x8071, 0x80f1, 0x8009, 0x8089, 0x8049, 0x80c9,
  0x8029, 0x80a9, 0x8069, 0x80e9, 0x8019, 0x8099, 0x8059, 0x80d9, 0x8039, 0x80b9,
  0x8079, 0x80f9, 0x8005, 0x8085, 0x8045, 0x80c5, 0x8025, 0x80a5, 0x8065, 0x80e5,
  0x8015, 0x8095, 0x8055, 0x80d5, 0x8035, 0x80b5, 0x8075, 0x80f5, 0x800d, 0x808d,
  0x804d, 0x80cd, 0x802d, 0x80ad, 0x806d, 0x80ed, 0x801d, 0x809d, 0x805d, 0x80dd,
  0x803d, 0x80bd, 0x807d, 0x80fd, 0x9013, 0x9113, 0x9093, 0x9193, 0x9053, 0x9153,
  0x90d3, 0x91d3, 0x9033, 0x9133, 0x90b3, 0x91b3, 0x9073, 0x9173, 0x90f3, 0x91f3,
  0x900b, 0x910b, 0x908b, 0x918b, 0x904b, 0x914b, 0x90cb, 0x91cb, 0x902b, 0x912b,
  0x90ab, 0x91ab, 0x906b, 0x916b, 0x90eb, 0x91eb, 0x901b, 0x911b, 0x909b, 0x919b,
  0x905b, 0x915b, 0x90db, 0x91db, 0x903b, 0x913b, 0x90bb, 0x91bb, 0x907b, 0x917b,
  0x90fb, 0x91fb, 0x9007, 0x9107, 0x9087, 0x9187, 0x9047, 0x9147, 0x90c7, 0x91c7,
  0x9027, 0x9127, 0x90a7, 0x91a7, 0x9067, 0x9167, 0x90e7, 0x91e7, 0x9017, 0x9117,
  0x9097, 0x9197, 0x9057, 0x9157, 0x90d7, 0x91d7, 0x9037, 0x9137, 0x90b7, 0x91b7,
  0x9077, 0x9177, 0x90f7, 0x91f7, 0x900f, 0x910f, 0x908f, 0x918f, 0x904f, 0x914f,
  0x90cf, 0x91cf, 0x902f, 0x912f, 0x90af, 0x91af, 0x906f, 0x916f, 0x90ef, 0x91ef,
  0x901f, 0x911f, 0x909f, 0x919f, 0x905f, 0x915f, 0x90df, 0x91df, 0x903f, 0x913f,
  0x90bf, 0x91bf, 0x907f, 0x917f, 0x90ff, 0x91ff, 0x7000, 0x7040, 0x7020, 0x7060,
  0x7010, 0x7050, 0x7030, 0x7070, 0x7008, 0x7048, 0x7028, 0x7068, 0x7018, 0x7058,
  0x7038, 0x7078, 0x7004, 0x7044, 0x7024, 0x7064, 0x7014, 0x7054, 0x7034, 0x7074,
  0x8003, 0x8083, 0x8043, 0x80c3, 0x8023, 0x80a3, 0x8063, 0x80e3
};

/* The fixed distance code: each of the 30 symbols is its own number in
   five bits, here with the bits reversed. */
static const unsigned char sp_zlib_fixed_dist_code[30] = {
   0, 16,  8, 24,  4, 20, 12, 28,  2, 18, 10, 26,  6, 22, 14,
  30,  1, 17,  9, 25,  5, 21, 13, 29,  3, 19, 11, 27,  7, 23
};

/* ------------------------------------------------------------------ deflate

   The compressor is zlib's: the same match search, the same lazy
   evaluation, the same blocks and the same Huffman trees, so a stream
   compressed comes out byte for byte as zlib's does (as CRuby's
   Zlib.deflate and Zlib::Deflate write it, and as ruby/spec compares it).
   The algorithm, its heuristics and its tie-breaks are those of zlib by
   Jean-loup Gailly and Mark Adler (deflate.c and trees.c, zlib.net); this
   is a separate implementation of them, with other strategies and other
   memory levels left out.

   What has to match, and why each piece is written the way it is:

   * The window is 2 * w_size bytes and slides by w_size once the position
     passes w_size + MAX_DIST. The upper half is moved down byte for byte
     as zlib moves it, and the bytes past the input are what zlib's are
     (zeros, or what the slide left), because the match search reads a
     little past the input and a different byte there picks a different
     match among equals.
   * Positions are 16-bit and 0 is "no match", as in zlib: the byte at
     position 0 is never a match source.
   * A block ends after lit_bufsize - 1 symbols (16383 at memLevel 8) or at
     the end of the input, and each block is stored, fixed or dynamic by
     zlib's size comparison. A stored block needs its bytes still in the
     window.
   * The Huffman trees are built on zlib's heap, ties broken by depth, the
     lengths capped at 15 (7 for the code-length code) by zlib's overflow
     repair, the code-length code run-length coded by zlib's rules. */

/* The length symbol (0-28) of a match length of 3-258. Lengths 3-10 have
   a symbol each; after them every four symbols cover twice the lengths of
   the four before, so the top bit of len - 3 picks the group and the two
   bits under it the symbol. 258 has a symbol of its own. */
static int sp_zlib_len_sym(size_t len) {
  uint64_t x = (uint64_t)len - 3;
  if (x < 8) return (int)x;
  if (len == 258) return 28;
  int top = 63 - SP_CLZ64(x);
  return 4 * (top - 1) + (int)((x >> (top - 2)) & 3);
}

/* The distance symbol (0-29) of a distance of 1-32768. Distances 1-4 have
   a symbol each; after them every two symbols cover twice the distances of
   the two before, so the top bit of d - 1 picks the pair and the bit under
   it the symbol. */
static int sp_zlib_dist_sym(size_t d) {
  uint64_t x = (uint64_t)d - 1;
  if (x < 4) return (int)x;
  int top = 63 - SP_CLZ64(x);
  return 2 * top + (int)((x >> (top - 1)) & 1);
}


#define SP_ZD_MIN_MATCH     3
#define SP_ZD_MAX_MATCH     258
#define SP_ZD_MIN_LOOKAHEAD (SP_ZD_MAX_MATCH + SP_ZD_MIN_MATCH + 1)
#define SP_ZD_TOO_FAR       4096   /* a length-3 match further back is not worth it */
#define SP_ZD_MEM_LEVEL     8
#define SP_ZD_LITERALS      256
#define SP_ZD_END_BLOCK     256
#define SP_ZD_L_CODES       286
#define SP_ZD_D_CODES       30
#define SP_ZD_BL_CODES      19
#define SP_ZD_HEAP_SIZE     (2 * SP_ZD_L_CODES + 1)
#define SP_ZD_MAX_BITS      15
#define SP_ZD_MAX_BL_BITS   7
#define SP_ZD_REP_3_6       16
#define SP_ZD_REPZ_3_10     17
#define SP_ZD_REPZ_11_138   18

/* A tree entry: `fc` is the frequency while the tree is built and the code
   after; `dl` is the parent while it is built and the code length after.
   The sharing is zlib's and is load-bearing: the length pass reads a
   node's parent where it then writes the length. */
typedef struct { uint16_t fc, dl; } sp_zd_ct;

typedef struct {
  sp_zd_ct *dyn;
  const sp_zd_ct *stat;          /* the fixed tree, NULL for the code-length tree */
  const unsigned char *extra;    /* extra bits per code from `base` on */
  int base, elems, max_length, max_code;
} sp_zd_desc;

/* zlib's configuration table, levels 0-9: { good_length, max_lazy,
   nice_length, max_chain }. Levels 1-3 match greedily (max_lazy is the
   longest match whose positions are all hashed), 4-9 lazily. */
static const unsigned short sp_zd_config[10][4] = {
  {  0,   0,   0,    0 },
  {  4,   4,   8,    4 },
  {  4,   5,  16,    8 },
  {  4,   6,  32,   32 },
  {  4,   4,  16,   16 },
  {  8,  16,  32,   32 },
  {  8,  16, 128,  128 },
  {  8,  32, 128,  256 },
  { 32, 128, 258, 1024 },
  { 32, 258, 258, 4096 },
};

static const unsigned char sp_zd_extra_blbits[SP_ZD_BL_CODES] = {
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 3, 7
};

typedef struct {
  sp_zlib_bw *w;
  const unsigned char *in;
  size_t in_len, in_pos;
  int level;

  unsigned char *window;
  uint16_t *prev, *head;
  unsigned w_size, w_mask, window_size;
  unsigned cleared;              /* the window's bytes below this were written or cleared */
  unsigned hash_mask, hash_shift, ins_h;
  long block_start;
  unsigned strstart, match_start, lookahead, insert;
  unsigned match_length, prev_match, prev_length;
  int match_available;
  unsigned matches;              /* level 0: window slides owed to the hash (2: clear it) */
  unsigned good_match, max_lazy, max_chain;
  int nice_match;

  unsigned char *sym_buf;
  unsigned sym_next, sym_end;

  sp_zd_ct dyn_ltree[SP_ZD_HEAP_SIZE];
  sp_zd_ct dyn_dtree[2 * SP_ZD_D_CODES + 1];
  sp_zd_ct bl_tree[2 * SP_ZD_BL_CODES + 1];
  sp_zd_ct static_ltree[288];
  sp_zd_ct static_dtree[SP_ZD_D_CODES];
  sp_zd_desc l_desc, d_desc, bl_desc;
  uint16_t bl_count[SP_ZD_MAX_BITS + 1];
  int heap[SP_ZD_HEAP_SIZE];
  int heap_len, heap_max;
  unsigned char depth[SP_ZD_HEAP_SIZE];
  unsigned long opt_len, static_len;
  size_t block_mark;             /* the output's whole bytes when the last block began */
  size_t stop_at;                /* stop at a block's end once the output reaches this
                                    (the space CRuby's buffer has; 0: never) */
  int wrap;                      /* the input's checksum: 0 none, 1 adler32, 2 crc32 */
  uint32_t check;
  uint64_t total_in;             /* the input read, as libz's strm->total_in */
  int data_type;                 /* libz's strm->data_type: 0 binary, 1 text, 2 unknown */
} sp_zd;

/* ---- the trees (zlib's trees.c) */

static void sp_zd_init_block(sp_zd *s) {
  for (int n = 0; n < SP_ZD_L_CODES; n++) s->dyn_ltree[n].fc = 0;
  for (int n = 0; n < SP_ZD_D_CODES; n++) s->dyn_dtree[n].fc = 0;
  for (int n = 0; n < SP_ZD_BL_CODES; n++) s->bl_tree[n].fc = 0;
  s->dyn_ltree[SP_ZD_END_BLOCK].fc = 1;
  s->opt_len = s->static_len = 0;
  s->sym_next = 0;
}

/* A literal (dist 0) or a match into the symbol buffer and the counts;
   1 when the buffer is full and the block has to go. */
static SP_INLINE int sp_zd_tally(sp_zd *s, unsigned dist, unsigned lc) {
  unsigned char *sym = s->sym_buf + s->sym_next;
  unsigned next = s->sym_next += 3;
  sym[0] = (unsigned char)dist;
  sym[1] = (unsigned char)(dist >> 8);
  sym[2] = (unsigned char)lc;
  if (dist == 0) s->dyn_ltree[lc].fc++;
  else {
    s->dyn_ltree[SP_ZD_LITERALS + 1 + sp_zlib_len_sym(lc + SP_ZD_MIN_MATCH)].fc++;
    s->dyn_dtree[sp_zlib_dist_sym(dist)].fc++;
  }
  return next == s->sym_end;
}

#define SP_ZD_SMALLER(tree, n, m, depth) \
  ((tree)[n].fc < (tree)[m].fc || ((tree)[n].fc == (tree)[m].fc && (depth)[n] <= (depth)[m]))

static void sp_zd_pqdownheap(sp_zd *s, const sp_zd_ct *tree, int k) {
  int v = s->heap[k];
  int j = k << 1;
  while (j <= s->heap_len) {
    if (j < s->heap_len && SP_ZD_SMALLER(tree, s->heap[j + 1], s->heap[j], s->depth)) j++;
    if (SP_ZD_SMALLER(tree, v, s->heap[j], s->depth)) break;
    s->heap[k] = s->heap[j];
    k = j;
    j <<= 1;
  }
  s->heap[k] = v;
}

/* The code lengths from the tree the heap holds, capped at max_length:
   an overflowing leaf takes the cap, and the counts are then repaired as
   zlib repairs them (a leaf moves down a level, two move up), the lengths
   handed out again in heap order. opt_len and static_len add up what the
   block costs in each code. */
static void sp_zd_gen_bitlen(sp_zd *s, sp_zd_desc *desc) {
  sp_zd_ct *tree = desc->dyn;
  const sp_zd_ct *stree = desc->stat;
  int max_code = desc->max_code, max_length = desc->max_length;
  int h, n, m, bits, xbits, overflow = 0;
  for (bits = 0; bits <= SP_ZD_MAX_BITS; bits++) s->bl_count[bits] = 0;
  tree[s->heap[s->heap_max]].dl = 0;   /* the root */
  for (h = s->heap_max + 1; h < SP_ZD_HEAP_SIZE; h++) {
    n = s->heap[h];
    bits = tree[tree[n].dl].dl + 1;
    if (bits > max_length) { bits = max_length; overflow++; }
    tree[n].dl = (uint16_t)bits;
    if (n > max_code) continue;   /* not a leaf */
    s->bl_count[bits]++;
    xbits = n >= desc->base ? desc->extra[n - desc->base] : 0;
    unsigned f = tree[n].fc;
    s->opt_len += (unsigned long)f * (unsigned)(bits + xbits);
    if (stree) s->static_len += (unsigned long)f * (unsigned)(stree[n].dl + xbits);
  }
  if (overflow == 0) return;
  do {
    bits = max_length - 1;
    while (s->bl_count[bits] == 0) bits--;
    s->bl_count[bits]--;
    s->bl_count[bits + 1] += 2;
    s->bl_count[max_length]--;
    overflow -= 2;
  } while (overflow > 0);
  for (bits = max_length; bits != 0; bits--) {
    n = s->bl_count[bits];
    while (n != 0) {
      m = s->heap[--h];
      if (m > max_code) continue;
      if ((unsigned)tree[m].dl != (unsigned)bits) {
        s->opt_len += ((unsigned long)bits - tree[m].dl) * tree[m].fc;
        tree[m].dl = (uint16_t)bits;
      }
      n--;
    }
  }
}

/* Canonical codes from the lengths, bit-reversed for the writer. */
static void sp_zd_gen_codes(sp_zd_ct *tree, int max_code, const uint16_t *bl_count) {
  uint16_t next_code[SP_ZD_MAX_BITS + 1];
  unsigned code = 0;
  for (int bits = 1; bits <= SP_ZD_MAX_BITS; bits++) {
    code = (code + bl_count[bits - 1]) << 1;
    next_code[bits] = (uint16_t)code;
  }
  for (int n = 0; n <= max_code; n++) {
    int len = tree[n].dl;
    if (len == 0) continue;
    unsigned c = next_code[len]++, r = 0;
    for (int i = 0; i < len; i++) { r = (r << 1) | (c & 1); c >>= 1; }
    tree[n].fc = (uint16_t)r;
  }
}

static void sp_zd_build_tree(sp_zd *s, sp_zd_desc *desc) {
  sp_zd_ct *tree = desc->dyn;
  const sp_zd_ct *stree = desc->stat;
  int elems = desc->elems;
  int n, m, max_code = -1, node;
  s->heap_len = 0;
  s->heap_max = SP_ZD_HEAP_SIZE;
  for (n = 0; n < elems; n++) {
    if (tree[n].fc != 0) {
      s->heap[++s->heap_len] = max_code = n;
      s->depth[n] = 0;
    }
    else tree[n].dl = 0;
  }
  /* A code needs two symbols at least: zlib forces them in, at 1 each. */
  while (s->heap_len < 2) {
    node = s->heap[++s->heap_len] = (max_code < 2 ? ++max_code : 0);
    tree[node].fc = 1;
    s->depth[node] = 0;
    s->opt_len--;
    if (stree) s->static_len -= stree[node].dl;
  }
  desc->max_code = max_code;
  for (n = s->heap_len / 2; n >= 1; n--) sp_zd_pqdownheap(s, tree, n);
  node = elems;
  do {
    n = s->heap[1];
    s->heap[1] = s->heap[s->heap_len--];
    sp_zd_pqdownheap(s, tree, 1);
    m = s->heap[1];
    s->heap[--s->heap_max] = n;
    s->heap[--s->heap_max] = m;
    tree[node].fc = (uint16_t)(tree[n].fc + tree[m].fc);
    s->depth[node] = (unsigned char)((s->depth[n] >= s->depth[m] ? s->depth[n] : s->depth[m]) + 1);
    tree[n].dl = tree[m].dl = (uint16_t)node;
    s->heap[1] = node++;
    sp_zd_pqdownheap(s, tree, 1);
  } while (s->heap_len >= 2);
  s->heap[--s->heap_max] = s->heap[1];
  sp_zd_gen_bitlen(s, desc);
  sp_zd_gen_codes(tree, max_code, s->bl_count);
}

/* Counts for the code-length code: runs of a length as 16, of zeros as 17
   or 18, under zlib's run limits. The entry past max_code is a guard. */
static void sp_zd_scan_tree(sp_zd *s, sp_zd_ct *tree, int max_code) {
  int prevlen = -1, curlen, nextlen = tree[0].dl, count = 0, max_count = 7, min_count = 4;
  if (nextlen == 0) { max_count = 138; min_count = 3; }
  tree[max_code + 1].dl = 0xffff;
  for (int n = 0; n <= max_code; n++) {
    curlen = nextlen;
    nextlen = tree[n + 1].dl;
    if (++count < max_count && curlen == nextlen) continue;
    else if (count < min_count) s->bl_tree[curlen].fc = (uint16_t)(s->bl_tree[curlen].fc + count);
    else if (curlen != 0) {
      if (curlen != prevlen) s->bl_tree[curlen].fc++;
      s->bl_tree[SP_ZD_REP_3_6].fc++;
    }
    else if (count <= 10) s->bl_tree[SP_ZD_REPZ_3_10].fc++;
    else s->bl_tree[SP_ZD_REPZ_11_138].fc++;
    count = 0;
    prevlen = curlen;
    if (nextlen == 0) { max_count = 138; min_count = 3; }
    else if (curlen == nextlen) { max_count = 6; min_count = 3; }
    else { max_count = 7; min_count = 4; }
  }
}

#define SP_ZD_SEND_CODE(s, c, tree) sp_zlib_bw_put((s)->w, (tree)[c].fc, (tree)[c].dl)

static void sp_zd_send_tree(sp_zd *s, const sp_zd_ct *tree, int max_code) {
  int prevlen = -1, curlen, nextlen = tree[0].dl, count = 0, max_count = 7, min_count = 4;
  if (nextlen == 0) { max_count = 138; min_count = 3; }
  for (int n = 0; n <= max_code; n++) {
    curlen = nextlen;
    nextlen = tree[n + 1].dl;
    if (++count < max_count && curlen == nextlen) continue;
    else if (count < min_count) {
      do { SP_ZD_SEND_CODE(s, curlen, s->bl_tree); } while (--count != 0);
    }
    else if (curlen != 0) {
      if (curlen != prevlen) { SP_ZD_SEND_CODE(s, curlen, s->bl_tree); count--; }
      SP_ZD_SEND_CODE(s, SP_ZD_REP_3_6, s->bl_tree);
      sp_zlib_bw_put(s->w, (uint64_t)(count - 3), 2);
    }
    else if (count <= 10) {
      SP_ZD_SEND_CODE(s, SP_ZD_REPZ_3_10, s->bl_tree);
      sp_zlib_bw_put(s->w, (uint64_t)(count - 3), 3);
    }
    else {
      SP_ZD_SEND_CODE(s, SP_ZD_REPZ_11_138, s->bl_tree);
      sp_zlib_bw_put(s->w, (uint64_t)(count - 11), 7);
    }
    count = 0;
    prevlen = curlen;
    if (nextlen == 0) { max_count = 138; min_count = 3; }
    else if (curlen == nextlen) { max_count = 6; min_count = 3; }
    else { max_count = 7; min_count = 4; }
  }
}

/* The code-length tree; answers the index in SP_Z_CLEN_ORDER of the last
   length sent (3 at least), and adds the tree's own cost to opt_len. */
static int sp_zd_build_bl_tree(sp_zd *s) {
  int max_blindex;
  sp_zd_scan_tree(s, s->dyn_ltree, s->l_desc.max_code);
  sp_zd_scan_tree(s, s->dyn_dtree, s->d_desc.max_code);
  sp_zd_build_tree(s, &s->bl_desc);
  for (max_blindex = SP_ZD_BL_CODES - 1; max_blindex >= 3; max_blindex--)
    if (s->bl_tree[SP_Z_CLEN_ORDER[max_blindex]].dl != 0) break;
  s->opt_len += 3 * ((unsigned long)max_blindex + 1) + 5 + 5 + 4;
  return max_blindex;
}

static void sp_zd_send_all_trees(sp_zd *s, int lcodes, int dcodes, int blcodes) {
  sp_zlib_bw_put(s->w, (uint64_t)(lcodes - 257), 5);
  sp_zlib_bw_put(s->w, (uint64_t)(dcodes - 1), 5);
  sp_zlib_bw_put(s->w, (uint64_t)(blcodes - 4), 4);
  for (int rank = 0; rank < blcodes; rank++)
    sp_zlib_bw_put(s->w, s->bl_tree[SP_Z_CLEN_ORDER[rank]].dl, 3);
  sp_zd_send_tree(s, s->dyn_ltree, lcodes - 1);
  sp_zd_send_tree(s, s->dyn_dtree, dcodes - 1);
}

/* The block's symbols in the codes of `ltree` and `dtree`, `bits` bits in
   all, so the output is reserved once. A match is 48 bits at most (15 and 5
   for the length, 15 and 13 for the distance) and at most 15 wait from
   before it, so the buffer is emptied once a symbol. */
static void sp_zd_compress_block(sp_zd *s, const sp_zd_ct *ltree, const sp_zd_ct *dtree, unsigned long bits) {
  sp_zlib_bw *w = s->w;
  sp_zlib_out *o = w->o;
  if (!sp_zlib_out_reserve(o, (size_t)(bits >> 3) + 16)) return;
  const unsigned char *sym = s->sym_buf, *end = sym + s->sym_next;
  unsigned char *out = o->p + o->len;
  uint64_t buf = w->buf;
  int cnt = w->cnt;
  for (;; sym += 3) {
    if (cnt > 15) {
      sp_zlib_store_le64(out, buf);
      out += cnt >> 3;
      buf >>= cnt & ~7;
      cnt &= 7;
    }
    if (sym == end) break;
    unsigned dist = sym[0] | ((unsigned)sym[1] << 8);
    unsigned lc = sym[2];
    if (dist == 0) {
      buf |= (uint64_t)ltree[lc].fc << cnt;
      cnt += ltree[lc].dl;
      continue;
    }
    int code = sp_zlib_len_sym(lc + SP_ZD_MIN_MATCH);
    const sp_zd_ct *e = &ltree[code + SP_ZD_LITERALS + 1];
    buf |= (uint64_t)e->fc << cnt;
    cnt += e->dl;
    buf |= (uint64_t)(lc + SP_ZD_MIN_MATCH - SP_Z_LEN_BASE[code]) << cnt;
    cnt += SP_Z_LEN_EXTRA[code];
    code = sp_zlib_dist_sym(dist);
    e = &dtree[code];
    buf |= (uint64_t)e->fc << cnt;
    cnt += e->dl;
    buf |= (uint64_t)(dist - SP_Z_DIST_BASE[code]) << cnt;
    cnt += SP_Z_DIST_EXTRA[code];
  }
  o->len = (size_t)(out - o->p);
  w->buf = buf;
  w->cnt = cnt;
  SP_ZD_SEND_CODE(s, SP_ZD_END_BLOCK, ltree);
}

static void sp_zd_stored_block(sp_zd *s, const unsigned char *buf, unsigned long len, int last) {
  sp_zlib_bw_put(s->w, (uint64_t)(last ? 1 : 0), 3);   /* BTYPE 00 */
  sp_zlib_bw_flush(s->w);
  unsigned char hdr[4] = {
    (unsigned char)len, (unsigned char)(len >> 8),
    (unsigned char)~len, (unsigned char)(~len >> 8)
  };
  sp_zlib_out_write(s->w->o, hdr, 4);
  if (len) sp_zlib_out_write(s->w->o, buf, len);
}

/* The block of symbols so far, as whichever of stored, fixed and dynamic
   zlib finds shortest (stored only while its bytes are in the window). */
/* The first block's literals as text or binary, as zlib's
   detect_data_type: binary when a control byte other than TAB, LF, CR (and
   7, 8, 11, 12, 26, 27) is in it, text when a printable or one of those is. */
static int sp_zd_detect_data_type(sp_zd *s) {
  unsigned long block_mask = 0xf3ffc07fUL;
  int n;
  for (n = 0; n <= 31; n++, block_mask >>= 1)
    if ((block_mask & 1) && s->dyn_ltree[n].fc != 0) return 0;
  if (s->dyn_ltree[9].fc != 0 || s->dyn_ltree[10].fc != 0 || s->dyn_ltree[13].fc != 0) return 1;
  for (n = 32; n < SP_ZD_LITERALS; n++)
    if (s->dyn_ltree[n].fc != 0) return 1;
  return 0;
}

static void sp_zd_flush_block(sp_zd *s, int last) {
  if (s->level > 0 && s->data_type == 2) s->data_type = sp_zd_detect_data_type(s);
  s->block_mark = s->w->o->len + (size_t)(s->w->cnt >> 3);
  const unsigned char *buf = s->block_start >= 0 ? s->window + s->block_start : NULL;
  unsigned long stored_len = (unsigned long)((long)s->strstart - s->block_start);
  sp_zd_build_tree(s, &s->l_desc);
  sp_zd_build_tree(s, &s->d_desc);
  int max_blindex = sp_zd_build_bl_tree(s);
  unsigned long opt_lenb = (s->opt_len + 3 + 7) >> 3;
  unsigned long static_lenb = (s->static_len + 3 + 7) >> 3;
  if (static_lenb <= opt_lenb) opt_lenb = static_lenb;
  if (stored_len + 4 <= opt_lenb && buf != NULL) sp_zd_stored_block(s, buf, stored_len, last);
  else if (static_lenb == opt_lenb) {
    sp_zlib_bw_put(s->w, (uint64_t)(2 + (last ? 1 : 0)), 3);   /* BTYPE 01 */
    sp_zd_compress_block(s, s->static_ltree, s->static_dtree, s->static_len);
  }
  else {
    sp_zlib_bw_put(s->w, (uint64_t)(4 + (last ? 1 : 0)), 3);   /* BTYPE 10 */
    sp_zd_send_all_trees(s, s->l_desc.max_code + 1, s->d_desc.max_code + 1, max_blindex + 1);
    sp_zd_compress_block(s, s->dyn_ltree, s->dyn_dtree, s->opt_len);
  }
  sp_zd_init_block(s);
  s->block_start = (long)s->strstart;
}

/* ---- the match search (zlib's deflate.c) */

#define SP_ZD_MAX_DIST(s) ((s)->w_size - SP_ZD_MIN_LOOKAHEAD)
#define SP_ZD_UPDATE_HASH(s, h, c) ((h) = (((h) << (s)->hash_shift) ^ (c)) & (s)->hash_mask)

/* Hash in the strings at `str` up to `end`, which a match covers. */
static SP_INLINE void sp_zd_insert_run(sp_zd *s, unsigned str, unsigned end) {
  const unsigned char *window = s->window;
  uint16_t *head = s->head, *prev = s->prev;
  unsigned h = s->ins_h, w_mask = s->w_mask, shift = s->hash_shift, mask = s->hash_mask;
  for (; str <= end; str++) {
    h = ((h << shift) ^ window[str + SP_ZD_MIN_MATCH - 1]) & mask;
    prev[str & w_mask] = head[h];
    head[h] = (uint16_t)str;
  }
  s->ins_h = h;
}

/* Hash the string at `str` in and answer the previous head of its chain. */
static SP_INLINE unsigned sp_zd_insert(sp_zd *s, unsigned str) {
  SP_ZD_UPDATE_HASH(s, s->ins_h, s->window[str + SP_ZD_MIN_MATCH - 1]);
  unsigned head = s->head[s->ins_h];
  s->prev[str & s->w_mask] = (uint16_t)head;
  s->head[s->ins_h] = (uint16_t)str;
  return head;
}

static void sp_zd_slide_run(uint16_t *t, unsigned n, uint16_t wsize) {
  for (unsigned i = 0; i < n; i++) t[i] = (uint16_t)(t[i] >= wsize ? t[i] - wsize : 0);
}

static void sp_zd_slide_hash(sp_zd *s) {
  sp_zd_slide_run(s->head, s->hash_mask + 1, (uint16_t)s->w_size);
  sp_zd_slide_run(s->prev, s->w_size, (uint16_t)s->w_size);
}

/* libz's read_buf: `n` bytes of input to `dst`, counted and checksummed. */
static void sp_zd_read(sp_zd *s, unsigned char *dst, size_t n) {
  const unsigned char *p = s->in + s->in_pos;
  memcpy(dst, p, n);
  if (s->wrap == 1) s->check = sp_zlib_adler32(s->check, p, n);
  else if (s->wrap == 2) s->check = sp_zlib_crc32(s->check, p, n);
  s->in_pos += n;
  s->total_in += n;
}

/* The output has reached the space CRuby gave the call: libz, finding
   avail_out 0 after a block, returns need_more there. */
#define SP_ZD_FULL(s) ((s)->stop_at && (s)->w->o->len + (size_t)((s)->w->cnt >> 3) >= (s)->stop_at)

/* Zeros from the end of what the window ever held up to `end`: the match
   search reads a little past the input and has to find zeros there, or what
   a slide left. */
static SP_INLINE void sp_zd_clear_window(sp_zd *s, unsigned end) {
  if (end > s->window_size + 8) end = s->window_size + 8;
  if (s->cleared >= end) return;
  memset(s->window + s->cleared, 0, end - s->cleared);
  s->cleared = end;
}

/* Slide the window when the position is far enough up, then read input
   into it, hashing the strings held back for want of bytes. */
static void sp_zd_fill_window(sp_zd *s) {
  unsigned wsize = s->w_size;
  do {
    unsigned more = s->window_size - s->lookahead - s->strstart;
    if (s->strstart >= wsize + SP_ZD_MAX_DIST(s)) {
      memcpy(s->window, s->window + wsize, wsize - more);
      s->match_start -= wsize;
      s->strstart -= wsize;
      s->block_start -= (long)wsize;
      if (s->insert > s->strstart) s->insert = s->strstart;
      sp_zd_slide_hash(s);
      more += wsize;
    }
    size_t avail = s->in_len - s->in_pos;
    if (avail == 0) break;
    unsigned n = avail < more ? (unsigned)avail : more;
    sp_zd_read(s, s->window + s->strstart + s->lookahead, n);
    s->lookahead += n;
    if (s->cleared < s->strstart + s->lookahead) s->cleared = s->strstart + s->lookahead;
    sp_zd_clear_window(s, s->strstart + s->lookahead + SP_ZD_MAX_MATCH + 8);
    if (s->lookahead + s->insert >= SP_ZD_MIN_MATCH) {
      unsigned str = s->strstart - s->insert;
      s->ins_h = s->window[str];
      SP_ZD_UPDATE_HASH(s, s->ins_h, s->window[str + 1]);
      while (s->insert) {
        SP_ZD_UPDATE_HASH(s, s->ins_h, s->window[str + SP_ZD_MIN_MATCH - 1]);
        s->prev[str & s->w_mask] = s->head[s->ins_h];
        s->head[s->ins_h] = (uint16_t)str;
        str++;
        s->insert--;
        if (s->lookahead + s->insert < SP_ZD_MIN_MATCH) break;
      }
    }
  } while (s->lookahead < SP_ZD_MIN_LOOKAHEAD && s->in_pos < s->in_len);
}

/* How far the bytes at `scan` and `match` agree, from byte 3 on and up to
   MAX_MATCH: bytes 0 and 1 are compared by the caller, and byte 2 is not
   compared at all -- equal hashes with the first two equal make it equal,
   which is zlib's reasoning and its reading. Eight bytes at a step; the
   window has slack for the step past the end. */
static SP_INLINE int sp_zd_match_len(const unsigned char *scan, const unsigned char *match) {
  int len = 3;
  while (len < SP_ZD_MAX_MATCH) {
    uint64_t x = sp_zlib_load_le64(scan + len) ^ sp_zlib_load_le64(match + len);
    if (x) {
      len += SP_CTZ64(x) >> 3;
      return len < SP_ZD_MAX_MATCH ? len : SP_ZD_MAX_MATCH;
    }
    len += 8;
  }
  return SP_ZD_MAX_MATCH;
}

/* zlib's longest_match: follow the chain from `cur_match`, a quarter of the
   way once the previous match is good already, keeping the first longest
   and stopping at nice_match. */
static unsigned sp_zd_longest_match(sp_zd *s, unsigned cur_match) {
  const unsigned char *window = s->window;
  const uint16_t *prev = s->prev;
  unsigned w_mask = s->w_mask, strstart = s->strstart, lookahead = s->lookahead;
  unsigned chain_length = s->max_chain;
  const unsigned char *scan = window + strstart;
  int best_len = (int)s->prev_length;
  int nice_match = s->nice_match;
  unsigned limit = strstart > SP_ZD_MAX_DIST(s) ? strstart - SP_ZD_MAX_DIST(s) : 0;
  uint16_t scan_start = sp_zlib_load_2(scan);
  uint16_t scan_end = sp_zlib_load_2(scan + best_len - 1);
  if ((unsigned)best_len >= s->good_match) chain_length >>= 2;
  if ((unsigned)nice_match > lookahead) nice_match = (int)lookahead;
  do {
    const unsigned char *match = window + cur_match;
    if (sp_zlib_load_2(match + best_len - 1) != scan_end || sp_zlib_load_2(match) != scan_start) continue;
    int len = sp_zd_match_len(scan, match);
    if (len > best_len) {
      s->match_start = cur_match;
      best_len = len;
      if (len >= nice_match) break;
      scan_end = sp_zlib_load_2(scan + best_len - 1);
    }
  } while ((cur_match = prev[cur_match & w_mask]) > limit && --chain_length != 0);
  return (unsigned)best_len <= lookahead ? (unsigned)best_len : lookahead;
}

/* libz's flush modes, as deflate() takes them: NO_FLUSH stops while the
   input could still extend a match, the others compress all of it; BLOCK
   (deflateParams') ends the block without the empty stored block a sync
   or full flush adds after it. */
#define SP_ZD_NO_FLUSH   0
#define SP_ZD_PARTIAL_FLUSH 1
#define SP_ZD_SYNC_FLUSH 2
#define SP_ZD_FULL_FLUSH 3
#define SP_ZD_FINISH     4
#define SP_ZD_BLOCK      5

/* What a pass over the input ended with, as libz's block_state: more input
   wanted, a block (or nothing) written for a flush, the last block written. */
#define SP_ZD_NEED_MORE   0
#define SP_ZD_BLOCK_DONE  1
#define SP_ZD_FINISH_DONE 2

/* The end of the input for a flush: the last block at FINISH (written even
   empty), otherwise the symbols waiting, if any, as a block. */
static int sp_zd_end_pass(sp_zd *s, int flush) {
  if (flush == SP_ZD_FINISH) { sp_zd_flush_block(s, 1); return SP_ZD_FINISH_DONE; }
  if (s->sym_next) {
    sp_zd_flush_block(s, 0);
    if (SP_ZD_FULL(s)) return SP_ZD_NEED_MORE;   /* the flush ends in the next call */
  }
  return SP_ZD_BLOCK_DONE;
}

/* Levels 1-3: take a match at once, hashing its strings when it is short. */
static int sp_zd_deflate_fast(sp_zd *s, int flush) {
  unsigned hash_head;
  for (;;) {
    if (s->lookahead < SP_ZD_MIN_LOOKAHEAD) {
      sp_zd_fill_window(s);
      if (s->lookahead < SP_ZD_MIN_LOOKAHEAD && flush == SP_ZD_NO_FLUSH) return SP_ZD_NEED_MORE;
      if (s->lookahead == 0) break;
    }
    hash_head = 0;
    if (s->lookahead >= SP_ZD_MIN_MATCH) hash_head = sp_zd_insert(s, s->strstart);
    if (hash_head != 0 && s->strstart - hash_head <= SP_ZD_MAX_DIST(s))
      s->match_length = sp_zd_longest_match(s, hash_head);
    int bflush;
    if (s->match_length >= SP_ZD_MIN_MATCH) {
      bflush = sp_zd_tally(s, s->strstart - s->match_start, s->match_length - SP_ZD_MIN_MATCH);
      s->lookahead -= s->match_length;
      if (s->match_length <= s->max_lazy && s->lookahead >= SP_ZD_MIN_MATCH) {
        s->match_length--;
        do {
          s->strstart++;
          (void)sp_zd_insert(s, s->strstart);
        } while (--s->match_length != 0);
        s->strstart++;
      }
      else {
        s->strstart += s->match_length;
        s->match_length = 0;
        s->ins_h = s->window[s->strstart];
        SP_ZD_UPDATE_HASH(s, s->ins_h, s->window[s->strstart + 1]);
      }
    }
    else {
      bflush = sp_zd_tally(s, 0, s->window[s->strstart]);
      s->lookahead--;
      s->strstart++;
    }
    if (bflush) {
      sp_zd_flush_block(s, 0);
      if (SP_ZD_FULL(s)) return SP_ZD_NEED_MORE;
    }
  }
  s->insert = s->strstart < SP_ZD_MIN_MATCH - 1 ? s->strstart : SP_ZD_MIN_MATCH - 1;
  return sp_zd_end_pass(s, flush);
}

/* Levels 4-9: a match is taken only when the next position does not start
   a longer one. */
static int sp_zd_deflate_slow(sp_zd *s, int flush) {
  unsigned hash_head;
  for (;;) {
    if (s->lookahead < SP_ZD_MIN_LOOKAHEAD) {
      sp_zd_fill_window(s);
      if (s->lookahead < SP_ZD_MIN_LOOKAHEAD && flush == SP_ZD_NO_FLUSH) return SP_ZD_NEED_MORE;
      if (s->lookahead == 0) break;
    }
    hash_head = 0;
    if (s->lookahead >= SP_ZD_MIN_MATCH) hash_head = sp_zd_insert(s, s->strstart);
    s->prev_length = s->match_length;
    s->prev_match = s->match_start;
    s->match_length = SP_ZD_MIN_MATCH - 1;
    if (hash_head != 0 && s->prev_length < s->max_lazy && s->strstart - hash_head <= SP_ZD_MAX_DIST(s)) {
      s->match_length = sp_zd_longest_match(s, hash_head);
      if (s->match_length <= 5 &&
          s->match_length == SP_ZD_MIN_MATCH && s->strstart - s->match_start > SP_ZD_TOO_FAR)
        s->match_length = SP_ZD_MIN_MATCH - 1;
    }
    if (s->prev_length >= SP_ZD_MIN_MATCH && s->match_length <= s->prev_length) {
      unsigned max_insert = s->strstart + s->lookahead - SP_ZD_MIN_MATCH;
      int bflush = sp_zd_tally(s, s->strstart - 1 - s->prev_match, s->prev_length - SP_ZD_MIN_MATCH);
      s->lookahead -= s->prev_length - 1;
      unsigned end = s->strstart + s->prev_length - 2;
      sp_zd_insert_run(s, s->strstart + 1, end < max_insert ? end : max_insert);
      s->strstart = end;
      s->prev_length = 0;
      s->match_available = 0;
      s->match_length = SP_ZD_MIN_MATCH - 1;
      s->strstart++;
      if (bflush) {
        sp_zd_flush_block(s, 0);
        if (SP_ZD_FULL(s)) return SP_ZD_NEED_MORE;
      }
    }
    else if (s->match_available) {
      if (sp_zd_tally(s, 0, s->window[s->strstart - 1])) sp_zd_flush_block(s, 0);
      s->strstart++;
      s->lookahead--;
      if (SP_ZD_FULL(s)) return SP_ZD_NEED_MORE;
    }
    else {
      s->match_available = 1;
      s->strstart++;
      s->lookahead--;
    }
  }
  if (s->match_available) {
    (void)sp_zd_tally(s, 0, s->window[s->strstart - 1]);
    s->match_available = 0;
  }
  s->insert = s->strstart < SP_ZD_MIN_MATCH - 1 ? s->strstart : SP_ZD_MIN_MATCH - 1;
  return sp_zd_end_pass(s, flush);
}

/* The level as zlib takes it: DEFAULT_COMPRESSION (-1) is 6. */
static int sp_zd_level(int level) {
  if (level < 0) return 6;
  return level > 9 ? 9 : level;
}

/* The window bits of the stream (9-15) from Ruby's window_bits: negative
   for raw deflate, +16 for gzip; zlib writes 8 as 9. */
static int sp_zd_wbits(int window_bits) {
  int b = window_bits < 0 ? -window_bits : window_bits & 15;
  if (b == 0 || b > 15) return 15;   /* (the Ruby side refuses these first) */
  return b < 9 ? 9 : b;
}

/* A level's match parameters, as zlib's configuration table gives them. */
static void sp_zd_set_level(sp_zd *s, int level) {
  s->level = level;
  s->good_match = sp_zd_config[level][0];
  s->max_lazy = sp_zd_config[level][1];
  s->nice_match = sp_zd_config[level][2];
  s->max_chain = sp_zd_config[level][3];
}

/* zlib's CLEAR_HASH: no string is found again, so no match reaches back. */
static void sp_zd_clear_hash(sp_zd *s) {
  memset(s->head, 0, (size_t)(s->hash_mask + 1) * sizeof(uint16_t));
}

static void sp_zd_free(sp_zd *s) {
  if (!s) return;
  free(s->window);
  free(s->prev);
  free(s->head);
  free(s->sym_buf);
  free(s);
}

/* An encoder at `level` (1-9) over a window of 2^wbits, as deflateInit2
   leaves one: nothing read, the hash empty. NULL when memory runs out. */
static sp_zd *sp_zd_new(int level, int wbits) {
  sp_zd *s = (sp_zd *)calloc(1, sizeof(sp_zd));
  if (!s) return NULL;
  unsigned hash_bits = SP_ZD_MEM_LEVEL + 7;
  unsigned lit_bufsize = 1u << (SP_ZD_MEM_LEVEL + 6);
  s->w_size = 1u << wbits;
  s->w_mask = s->w_size - 1;
  s->window_size = 2 * s->w_size;
  s->hash_mask = (1u << hash_bits) - 1;
  s->hash_shift = (hash_bits + SP_ZD_MIN_MATCH - 1) / SP_ZD_MIN_MATCH;
  /* 8 bytes of slack past the window for the match compare's last step. Its
     bytes are cleared as the input nears them (sp_zd_clear_window), and prev
     is read only where a string was put in: a short input touches little of
     either. */
  s->window = (unsigned char *)malloc(s->window_size + 8);
  s->prev = (uint16_t *)malloc(s->w_size * sizeof(uint16_t));
  s->head = (uint16_t *)calloc(s->hash_mask + 1, sizeof(uint16_t));
  s->sym_buf = (unsigned char *)malloc((size_t)lit_bufsize * 3);
  if (!s->window || !s->prev || !s->head || !s->sym_buf) { sp_zd_free(s); return NULL; }
  s->sym_end = (lit_bufsize - 1) * 3;
  sp_zd_set_level(s, level);
  s->data_type = 2;
  s->match_length = s->prev_length = SP_ZD_MIN_MATCH - 1;
  for (int i = 0; i < 288; i++) {
    unsigned c = sp_zlib_fixed_lit_code[i];
    s->static_ltree[i].fc = (uint16_t)(c & 0xfff);
    s->static_ltree[i].dl = (uint16_t)(c >> 12);
  }
  for (int i = 0; i < SP_ZD_D_CODES; i++) {
    s->static_dtree[i].fc = sp_zlib_fixed_dist_code[i];
    s->static_dtree[i].dl = 5;
  }
  s->l_desc.dyn = s->dyn_ltree; s->l_desc.stat = s->static_ltree; s->l_desc.extra = SP_Z_LEN_EXTRA;
  s->l_desc.base = SP_ZD_LITERALS + 1; s->l_desc.elems = SP_ZD_L_CODES; s->l_desc.max_length = SP_ZD_MAX_BITS;
  s->d_desc.dyn = s->dyn_dtree; s->d_desc.stat = s->static_dtree; s->d_desc.extra = SP_Z_DIST_EXTRA;
  s->d_desc.base = 0; s->d_desc.elems = SP_ZD_D_CODES; s->d_desc.max_length = SP_ZD_MAX_BITS;
  s->bl_desc.dyn = s->bl_tree; s->bl_desc.stat = NULL; s->bl_desc.extra = sp_zd_extra_blbits;
  s->bl_desc.base = 0; s->bl_desc.elems = SP_ZD_BL_CODES; s->bl_desc.max_length = SP_ZD_MAX_BL_BITS;
  sp_zd_init_block(s);
  return s;
}

/* Back to the start of a stream, as deflateReset: the hash and the
   positions, not the window's bytes, which zlib leaves for the match
   search to read past the input. */
static void sp_zd_reset(sp_zd *s) {
  sp_zd_clear_hash(s);
  s->strstart = 0; s->block_start = 0; s->lookahead = 0; s->insert = 0;
  s->match_length = s->prev_length = SP_ZD_MIN_MATCH - 1;
  s->match_available = 0;
  s->ins_h = 0;
  s->data_type = 2;
  sp_zd_init_block(s);
}

/* One pass of deflate() over `n` bytes at `p` for `flush`. */
static int sp_zd_pass(sp_zd *s, sp_zlib_bw *w, const unsigned char *p, size_t n, int flush) {
  s->w = w;
  s->in = p; s->in_len = n; s->in_pos = 0;
  return s->level <= 3 ? sp_zd_deflate_fast(s, flush) : sp_zd_deflate_slow(s, flush);
}

/* `n` bytes at `p` as deflate blocks through `w`, as zlib writes them for
   one call that has all of the input, the last with BFINAL, at a level
   above 0. 0, or -1 when the state could not be allocated. */
static int sp_zlib_deflate_into(sp_zlib_bw *w, const unsigned char *p, size_t n, int level, int wbits) {
  level = sp_zd_level(level);
  sp_zd *s = sp_zd_new(level, wbits);
  if (!s) return -1;
  (void)sp_zd_pass(s, w, p, n, SP_ZD_FINISH);
  sp_zd_free(s);
  return 0;
}

/* zlib's FLG level bits: 0 for levels 0-1, 1 for 2-5, 2 for 6, 3 for 7-9. */
static unsigned char sp_zd_zlib_flg(int level, int wbits) {
  level = sp_zd_level(level);
  unsigned flags = level < 2 ? 0 : level < 6 ? 1 : level == 6 ? 2 : 3;
  unsigned header = ((8u + ((unsigned)(wbits - 8) << 4)) << 8) | (flags << 6);
  header += 31 - header % 31;
  return (unsigned char)header;
}

/* The output from `off` onwards as a length-set BINARY string on the GC heap,
   its buffer freed; NULL, with the error message set, when it could not be
   grown. */
static const char *sp_zlib_out_str_from(sp_zlib_out *o, size_t off) {
  if (o->err) { free(o->p); o->p = NULL; sp_zlib_err = "out of memory"; return NULL; }
  size_t n = o->len - off;
  char *r = sp_str_alloc_raw(n + 1);
  if (n) memcpy(r, o->p + off, n);
  r[n] = 0;
  sp_str_set_len(r, n);
  sp_str_mark_binary(r);
  free(o->p);
  return r;
}

static const char *sp_zlib_out_str(sp_zlib_out *o) {
  return sp_zlib_out_str_from(o, 0);
}

static int sp_zlib_deflate_level0(sp_zlib_out *o, const unsigned char *p, size_t n, int wbits, int kind);

/* The whole of `src` compressed as zlib compresses it in one call, in the
   wrapper that `window_bits` names: a zlib stream, a gzip member, or raw
   deflate. NULL, with the error message set, when memory runs out. */
const char *sp_zlib_deflate(const char *src, sp_int level, sp_int window_bits) {SP_GC_ROOT_STR(src);
  sp_zlib_err = NULL;
  size_t n = src ? sp_str_byte_len(src) : 0;
  const unsigned char *p = (const unsigned char *)src;
  int kind = sp_zlib_wrap_kind((int)window_bits);
  if (kind == SP_Z_AUTO) kind = SP_Z_ZLIB;   /* nothing to detect when writing */

  sp_zlib_out o;
  o.p = NULL; o.len = 0; o.cap = 0; o.err = 0;

  int wbits = sp_zd_wbits((int)window_bits);
  if (kind == SP_Z_ZLIB) {
    /* CMF: deflate and the window; FLG: the level, and the pair divides by 31 */
    sp_zlib_out_byte(&o, (unsigned char)(8 + ((wbits - 8) << 4)));
    sp_zlib_out_byte(&o, sp_zd_zlib_flg((int)level, wbits));
  }
  else if (kind == SP_Z_GZIP) {
    /* libz's: no mtime, XFL 2 at level 9 and 4 below level 2, OS Unix */
    int lv = sp_zd_level((int)level);
    unsigned char hdr[10] = { 0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 3 };
    hdr[8] = (unsigned char)(lv == 9 ? 2 : lv < 2 ? 4 : 0);
    sp_zlib_out_write(&o, hdr, 10);
  }

  sp_zlib_bw w;
  w.o = &o; w.buf = 0; w.cnt = 0;
  if (sp_zd_level((int)level) == 0) {
    if (sp_zlib_deflate_level0(&o, p, n, wbits, kind) < 0) o.err = 1;
  }
  else if (sp_zlib_deflate_into(&w, p, n, (int)level, wbits) < 0) o.err = 1;
  sp_zlib_bw_flush(&w);

  if (kind == SP_Z_ZLIB) {
    uint32_t a = sp_zlib_adler32(1, p, n);
    sp_zlib_out_byte(&o, (unsigned char)(a >> 24));
    sp_zlib_out_byte(&o, (unsigned char)(a >> 16));
    sp_zlib_out_byte(&o, (unsigned char)(a >> 8));
    sp_zlib_out_byte(&o, (unsigned char)a);
  }
  else if (kind == SP_Z_GZIP) {
    uint32_t c = sp_zlib_crc32(0, p, n);
    sp_zlib_out_byte(&o, (unsigned char)c);
    sp_zlib_out_byte(&o, (unsigned char)(c >> 8));
    sp_zlib_out_byte(&o, (unsigned char)(c >> 16));
    sp_zlib_out_byte(&o, (unsigned char)(c >> 24));
    uint32_t sz = (uint32_t)n;
    sp_zlib_out_byte(&o, (unsigned char)sz);
    sp_zlib_out_byte(&o, (unsigned char)(sz >> 8));
    sp_zlib_out_byte(&o, (unsigned char)(sz >> 16));
    sp_zlib_out_byte(&o, (unsigned char)(sz >> 24));
  }

  return sp_zlib_out_str(&o);
}

/* ------------------------------------------------- deflate in pieces

   Zlib::Deflate keeps its encoder here between calls, as libz keeps a
   z_stream: the window, the hash chains, the symbols of the block not yet
   written, and the bits short of a byte. Each call is one of CRuby's
   zstream runs -- deflate() until the input is taken -- and answers the
   whole bytes it wrote. The Ruby side writes the wrapper (header, trailer,
   checksum) and hands the header in with the first call, where libz writes
   it into the same buffer.

   CRuby's output buffer, modelled. A flush ends with an empty stored block
   (00 00 ff ff after the bits); when that block fills the space CRuby gave
   the call, deflate() returns, CRuby grows the buffer and calls again with
   the same flush, and libz writes a second empty block. So where the
   buffer ends decides the bytes, and this tracks it as zlib.c grows it:
   1024 bytes at first; then, without a block, half the length so far
   (2048 to 16384 at a time); with a block given, up to 16384, where the
   block takes it. A Ruby call that hands its output back (deflate, flush,
   finish, flush_next_out) drops the buffer; << and params keep adding to
   it. Where libz returns with the buffer full and more to write, the rest
   stays its pending output (owed here) and the next call hands it over:
   after #params, and at each hand-over to a block, where the run stops
   with the input it had not read (held_in) until the block is done.
   Level 0 follows the buffer call by call (level 0, below). */

typedef struct { size_t len, cap, avail; int live; } sp_zlib_obuf;

typedef struct sp_zlib_deflater_s {
  sp_int cls_id;              /* object header: runtime class id, compiler-stamped */
  sp_zd *s;                   /* the encoder, made at the first pass */
  sp_zlib_bw w;               /* the bits short of a byte; w.o is the call's output */
  int level, wbits;
  int last_flush;             /* libz's: -2 before the first call */
  int started;                /* the first call was made (the header went out) */
  int finished;
  int trailed;                /* the trailer is written (level 0 writes it in the call
                                 that finishes, which a block can stop before) */
  int closed;                 /* Zlib::Deflate#close freed the encoder */
  int broken;                 /* output was lost to an allocation after the
                                 input was taken: the stream cannot go on */
  int gc;                     /* a GC object (Zlib::DeflateState), not one-shot's on the stack */
  unsigned char *owed;        /* written past CRuby's buffer (#params, a block's
                                 hand-over): libz's pending output, handed
                                 over by the next call */
  size_t owed_len;
  unsigned char *held_in;     /* input not read yet: a run the block stopped, or a
                                 refused flush mode (CRuby keeps its input); read
                                 from held_pos on, so a run going on after each
                                 hand-over copies nothing */
  size_t held_len, held_pos;
  int wrap;                   /* the checksum: 0 raw, 1 adler32 (zlib), 2 crc32 (gzip) */
  int stopped;                /* the last run stopped where CRuby hands its buffer to
                                 the block; the next call goes on with it */
  size_t held;                /* the malloc'd bytes, as counted to the GC */
  sp_zlib_obuf ob;
} sp_zlib_deflater;

/* The encoder's and the held input's bytes are counted to the object's
   header (sp_gc_payload_resize), as a String's are: about 250 KB a
   deflater at the default window, which a program making many would
   otherwise grow by without a collection. */
static void sp_zlib_deflater_count(sp_zlib_deflater *d) {
  if (!d->gc) return;
  size_t now = 0;
  if (d->s) {
    sp_zd *s = d->s;
    now += sizeof(sp_zd) + s->window_size + 8 + (size_t)s->w_size * sizeof(uint16_t) +
           (size_t)(s->hash_mask + 1) * sizeof(uint16_t) + (size_t)s->sym_end + 3;
  }
  if (now != d->held) { sp_gc_payload_resize(d, d->held, now); d->held = now; }
}

/* The bytes libz still owes, put in the call's output first (its first
   deflate() call hands them over). Taken from the deflater so a new #params
   can owe its own; given back by a call that fails before taking input. */
typedef struct { unsigned char *p; size_t n; } sp_zlib_owed;

static sp_zlib_owed sp_zlib_owed_take(sp_zlib_deflater *d, sp_zlib_out *o) {
  sp_zlib_owed w;
  w.p = d->owed; w.n = d->owed_len;
  d->owed = NULL; d->owed_len = 0;
  if (w.n) sp_zlib_out_write(o, w.p, w.n);
  return w;
}

static void sp_zlib_owed_back(sp_zlib_deflater *d, sp_zlib_owed w) {
  d->owed = w.p; d->owed_len = w.n;
}

static void sp_zlib_deflater_release(sp_zlib_deflater *d) {
  sp_zd_free(d->s); d->s = NULL;
  free(d->owed); d->owed = NULL; d->owed_len = 0;
  free(d->held_in); d->held_in = NULL; d->held_len = d->held_pos = 0;
  sp_zlib_deflater_count(d);
}

/* `n` bytes added at the end of the held input. -1 when memory runs out. */
static int sp_zlib_held_add(sp_zlib_deflater *d, const unsigned char *p, size_t n) {
  if (!n) return 0;
  if (d->held_pos) {
    memmove(d->held_in, d->held_in + d->held_pos, d->held_len - d->held_pos);
    d->held_len -= d->held_pos;
    d->held_pos = 0;
  }
  unsigned char *np = (unsigned char *)realloc(d->held_in, d->held_len + n);
  if (!np) return -1;
  memcpy(np + d->held_len, p, n);
  d->held_in = np;
  d->held_len += n;
  return 0;
}

/* The held input from now on: `n` bytes at `p`, copied once (the old held
   input dropped). -1 when memory runs out. */
static int sp_zlib_held_set(sp_zlib_deflater *d, const unsigned char *p, size_t n) {
  unsigned char *q = NULL;
  if (n) {
    q = (unsigned char *)malloc(n);
    if (!q) return -1;
    memcpy(q, p, n);
  }
  free(d->held_in);
  d->held_in = q; d->held_len = n; d->held_pos = 0;
  return 0;
}

void sp_zlib_deflater_fin(void *p) {
  sp_zlib_deflater_release((sp_zlib_deflater *)p);
}

sp_zlib_deflater *sp_zlib_deflater_new(sp_int cls_id, sp_int level, sp_int window_bits) {
  sp_zlib_deflater *d = (sp_zlib_deflater *)sp_gc_alloc(sizeof(sp_zlib_deflater), sp_zlib_deflater_fin, NULL);
  memset(d, 0, sizeof *d);
  d->cls_id = cls_id;
  d->gc = 1;
  d->level = sp_zd_level((int)level);
  d->wbits = sp_zd_wbits((int)window_bits);
  d->wrap = window_bits < 0 ? 0 : window_bits >= 24 ? 2 : 1;
  d->last_flush = -2;
  return d;
}

static sp_zlib_deflater *sp_zlib_deflater_of(sp_RbVal v) {
  return v.tag != SP_TAG_NIL ? (sp_zlib_deflater *)v.v.p : NULL;
}

/* The deflater behind `v` when it can take a call; otherwise NULL, with
   the StreamError code set (closed, or broken by a lost output). */
static sp_zlib_deflater *sp_zlib_deflater_usable(sp_RbVal v) {
  sp_zlib_deflater *d = sp_zlib_deflater_of(v);
  if (d && !d->closed && !d->broken) return d;
  sp_zlib_code = -2;
  sp_zlib_err = "stream error";
  return NULL;
}

/* CRuby growing its buffer once it is full: a first one of 1024 bytes;
   with a block, up to 16384 bytes in all, handed over when full; without
   one, half the length so far (2048 at least), never more than 16384 a
   step. */
static void sp_zlib_obuf_grow(sp_zlib_obuf *b, int block) {
  if (!b->live) { b->live = 1; b->len = 0; b->cap = 1024; b->avail = 1024; return; }
  if (block) {
    if (b->len >= 16384) b->len = 0;
    b->cap = 16384;
    b->avail = 16384 - b->len;
    return;
  }
  if (b->cap - b->len >= 16384) { b->avail = 16384; return; }
  size_t inc = b->len / 2;
  if (inc < 2048) inc = 2048;
  b->cap = b->len + inc;
  b->avail = inc < 16384 ? inc : 16384;
}

/* `n` bytes written into the buffer, which grows each time it is full:
   CRuby calls deflate() again whenever avail_out reaches 0. */
static void sp_zlib_obuf_put(sp_zlib_obuf *b, size_t n, int block) {
  while (n >= b->avail) {
    n -= b->avail;
    b->len += b->avail;
    b->avail = 0;
    sp_zlib_obuf_grow(b, block);
  }
  b->len += n;
  b->avail -= n;
}

/* `n` bytes written by a call after which CRuby does not grow its buffer
   (#params: deflateParams returns, and rb_deflate_params leaves the buffer
   full): a full buffer is grown when the next run starts. */
static void sp_zlib_obuf_fill(sp_zlib_obuf *b, size_t n) {
  while (n > b->avail) {
    n -= b->avail;
    b->len += b->avail;
    b->avail = 0;
    sp_zlib_obuf_grow(b, 0);
  }
  b->len += n;
  b->avail -= n;
}

/* How many bytes from now until CRuby hands its buffer to the block: the
   first time a full buffer holds 16384 bytes or more. */
static size_t sp_zlib_obuf_yield_at(sp_zlib_obuf b) {
  size_t at = 0;
  for (int k = 0; k < 64; k++) {
    at += b.avail;
    b.len += b.avail;
    b.avail = 0;
    if (b.len >= 16384) break;
    sp_zlib_obuf_grow(&b, 1);
  }
  return at;
}

/* The bytes written so far in this call: the output and the whole bytes
   still in the bit buffer. */
static size_t sp_zlib_deflater_written(const sp_zlib_deflater *d) {
  return d->w.o->len + (size_t)(d->w.cnt >> 3);
}

/* libz's block_done for `flush`: a partial flush's empty static block
   (_tr_align), or the empty stored block of a sync or full flush, a full
   one forgetting the history. */
static void sp_zlib_deflater_end_mark(sp_zlib_deflater *d, int flush) {
  if (flush == SP_ZD_PARTIAL_FLUSH) {
    sp_zlib_bw_put(&d->w, 2, 3);   /* BFINAL 0, BTYPE 01: fixed codes */
    sp_zlib_bw_put(&d->w, 0, 7);   /* the end of block, seven zero bits */
    return;
  }
  sp_zlib_bw_put(&d->w, 0, 3);   /* BFINAL 0, BTYPE 00: stored */
  sp_zlib_bw_flush(&d->w);
  static const unsigned char sync[4] = { 0x00, 0x00, 0xff, 0xff };   /* LEN 0, NLEN */
  sp_zlib_out_write(d->w.o, sync, 4);
  if (flush == SP_ZD_FULL_FLUSH && d->s) {
    sp_zd_clear_hash(d->s);
    if (d->s->lookahead == 0) { d->s->strstart = 0; d->s->block_start = 0; d->s->insert = 0; }
  }
}

/* The end of a flush after its blocks (libz's block_done): the empty
   stored block of a sync or full flush (a full one forgetting the history),
   or a partial flush's empty static block. libz writes it again in the next
   deflate() call when one fills the space its call had; so it is written
   again here, except where that space ends at `yield_at`, CRuby handing
   its buffer to the block: there the run stops, and the next call writes
   it. 1 when the run stopped. `b` is the buffer as the call began. */
static int sp_zlib_deflater_marker(sp_zlib_deflater *d, const sp_zlib_obuf *b, int flush, int block, size_t yield_at) {
  for (;;) {
    size_t p0 = sp_zlib_deflater_written(d);
    sp_zlib_obuf at = *b;
    sp_zlib_obuf_put(&at, p0, block);
    sp_zlib_deflater_end_mark(d, flush);
    if (d->w.o->err) return 0;   /* the output is lost; the caller reports it */
    if (sp_zlib_deflater_written(d) - p0 < at.avail) return 0;
    if (yield_at && p0 + at.avail >= yield_at) return 1;
  }
}

/* The encoder, made at the first pass that needs it. -1 when memory runs
   out. */
static int sp_zlib_deflater_encoder(sp_zlib_deflater *d) {
  if (!d->s) {
    d->s = sp_zd_new(d->level, d->wbits);
    if (!d->s) return -1;
    d->s->wrap = d->wrap;
    d->s->check = d->wrap == 2 ? 0 : 1;   /* libz's strm->adler to start */
    sp_zlib_deflater_count(d);
  }
  return 0;
}

/* One pass at a level above 0 for `flush` over `n` bytes: libz's deflate()
   once it has room. */
static int sp_zlib_deflater_pass(sp_zlib_deflater *d, const unsigned char *p, size_t n, int flush) {
  sp_zd *s = d->s;
  if (n == 0 && s->lookahead == 0 && flush == SP_ZD_NO_FLUSH) return SP_ZD_NEED_MORE;
  return sp_zd_pass(s, &d->w, p, n, flush);
}

/* The call's output as a BINARY string, the bits short of a byte kept for
   the next call (all of them written at the end of the stream). */
static const char *sp_zlib_deflater_out(sp_zlib_deflater *d, sp_zlib_out *o, size_t keep) {
  sp_zlib_bw *w = &d->w;
  if (d->finished) sp_zlib_bw_flush(w);
  else {
    while (w->cnt >= 8) {
      sp_zlib_out_byte(o, (unsigned char)(w->buf & 0xff));
      w->buf >>= 8;
      w->cnt -= 8;
    }
  }
  w->o = NULL;
  /* past `keep`, the bytes stay libz's pending output (#params) */
  if (!o->err && keep < o->len) {
    size_t n = o->len - keep;
    unsigned char *q = (unsigned char *)malloc(n);
    if (!q) o->err = 1;
    else { memcpy(q, o->p + keep, n); d->owed = q; d->owed_len = n; o->len = keep; }
  }
  return sp_zlib_out_str(o);
}

/* The trailer libz writes after the last block: the adler32 (big-endian)
   of a zlib stream, the crc32 and length (little-endian) of a gzip one. */
static void sp_zlib_deflater_trailer(sp_zlib_deflater *d, sp_zlib_out *o) {
  sp_zd *s = d->s;
  uint32_t c = s->check, len = (uint32_t)s->total_in;
  if (d->wrap == 1) {
    unsigned char t[4] = { (unsigned char)(c >> 24), (unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c };
    sp_zlib_out_write(o, t, 4);
  }
  else if (d->wrap == 2) {
    unsigned char t[8] = { (unsigned char)c, (unsigned char)(c >> 8), (unsigned char)(c >> 16), (unsigned char)(c >> 24),
                           (unsigned char)len, (unsigned char)(len >> 8), (unsigned char)(len >> 16), (unsigned char)(len >> 24) };
    sp_zlib_out_write(o, t, 8);
  }
}

/* ---- level 0, call by call

   libz's level 0 (deflate_stored) sizes its stored blocks by the output
   space of each deflate() call: it copies a block straight to the output
   when the space takes at least a window's worth (or all that is left at a
   flush), and otherwise keeps the input in its window and writes a block
   through its pending buffer, which the next calls drain. So this one is
   run as CRuby runs it: deflate() after deflate(), each with the space
   left in CRuby's buffer (sp_zlib_obuf), the buffer grown whenever a call
   fills it. `sent` is how much of the output libz has handed over; the
   rest of what was written is its pending buffer. */

typedef struct {
  sp_zlib_deflater *d;
  sp_zlib_obuf b;       /* CRuby's buffer, `b.avail` the call's avail_out */
  size_t sent;
  int block;
} sp_zlib_call;

static size_t sp_zlib_call_pending(const sp_zlib_call *c) {
  return sp_zlib_deflater_written(c->d) - c->sent;
}

/* libz's flush_pending: as much as the space takes */
static void sp_zlib_call_flush(sp_zlib_call *c) {
  size_t n = sp_zlib_call_pending(c);
  if (n > c->b.avail) n = c->b.avail;
  c->sent += n; c->b.len += n; c->b.avail -= n;
}

/* `n` bytes copied straight to the output, past the pending buffer */
static void sp_zlib_call_direct(sp_zlib_call *c, const unsigned char *p, size_t n) {
  sp_zlib_out_write(c->d->w.o, p, n);
  c->sent += n; c->b.len += n; c->b.avail -= n;
}

/* `n` bytes of input straight to the output: libz's read_buf into
   next_out, counted and checksummed. */
static void sp_zlib_call_read(sp_zlib_call *c, size_t n) {
  sp_zlib_out *o = c->d->w.o;
  sp_zd *s = c->d->s;
  if (!sp_zlib_out_reserve(o, n)) { s->in_pos += n; return; }   /* lost: the caller reports it */
  sp_zd_read(s, o->p + o->len, n);
  o->len += n;
  c->sent += n; c->b.len += n; c->b.avail -= n;
}

#define SP_ZD_MIN(a, b) ((a) < (b) ? (a) : (b))
#define SP_ZD_MAX_STORED 65535u
#define SP_ZD_FINISH_STARTED 3

/* zlib's deflate_stored: stored blocks sized by the space this call has. */
static int sp_zd_deflate_stored(sp_zlib_call *c, int flush) {
  sp_zlib_deflater *d = c->d;
  sp_zd *s = d->s;
  sp_zd_clear_window(s, s->window_size + 8);   /* it writes the window itself */
  sp_zlib_bw *w = &d->w;
  unsigned pending_buf_size = 4u << (SP_ZD_MEM_LEVEL + 6);
  unsigned min_block = SP_ZD_MIN(pending_buf_size - 5, s->w_size);
  int last = 0;
  unsigned len, left, have;
  size_t used = s->in_len - s->in_pos;
  /* blocks of at least min_block (or the rest, at a flush) straight to the
     output, while the space takes them */
  do {
    size_t avail_in = s->in_len - s->in_pos;
    len = SP_ZD_MAX_STORED;
    have = ((unsigned)(w->cnt & 7) + 42) >> 3;   /* the block header's bytes */
    if (c->b.avail < have) break;
    have = (unsigned)SP_ZD_MIN(c->b.avail - have, (size_t)0xffffffffu);
    left = (unsigned)(s->strstart - s->block_start);
    if (left < len && avail_in < len - left) len = left + (unsigned)avail_in;
    if (len > have) len = have;
    int all = len >= left && len - left == avail_in;
    if (len < min_block && ((len == 0 && flush != SP_ZD_FINISH) || flush == SP_ZD_NO_FLUSH || !all))
      break;
    last = flush == SP_ZD_FINISH && all ? 1 : 0;
    sp_zlib_bw_put(w, (uint64_t)last, 3);   /* BTYPE 00 */
    sp_zlib_bw_flush(w);
    unsigned char hdr[4] = {
      (unsigned char)len, (unsigned char)(len >> 8),
      (unsigned char)~len, (unsigned char)(~len >> 8)
    };
    sp_zlib_out_write(w->o, hdr, 4);
    sp_zlib_call_flush(c);
    if (left) {
      if (left > len) left = len;
      sp_zlib_call_direct(c, s->window + s->block_start, left);
      s->block_start += left;
      len -= left;
    }
    if (len) sp_zlib_call_read(c, len);
  } while (last == 0);

  /* the window keeps the last w_size bytes of what went straight out */
  used -= s->in_len - s->in_pos;
  if (used) {
    if (used >= s->w_size) {
      s->matches = 2;   /* the hash is cleared when matching resumes */
      memcpy(s->window, s->in + s->in_pos - s->w_size, s->w_size);
      s->strstart = s->w_size;
      s->insert = s->strstart;
    }
    else {
      if (s->window_size - s->strstart <= used) {
        s->strstart -= s->w_size;
        memcpy(s->window, s->window + s->w_size, s->strstart);
        if (s->matches < 2) s->matches++;
        if (s->insert > s->strstart) s->insert = s->strstart;
      }
      memcpy(s->window + s->strstart, s->in + s->in_pos - used, used);
      s->strstart += (unsigned)used;
      s->insert += SP_ZD_MIN((unsigned)used, s->w_size - s->insert);
    }
    s->block_start = (long)s->strstart;
  }
  if (last) return SP_ZD_FINISH_DONE;
  size_t avail_in = s->in_len - s->in_pos;
  if (flush != SP_ZD_NO_FLUSH && flush != SP_ZD_FINISH && avail_in == 0 && (long)s->strstart == s->block_start)
    return SP_ZD_BLOCK_DONE;

  /* the rest of the input into the window */
  have = s->window_size - s->strstart;
  if (avail_in > have && s->block_start >= (long)s->w_size) {
    s->block_start -= (long)s->w_size;
    s->strstart -= s->w_size;
    memcpy(s->window, s->window + s->w_size, s->strstart);
    if (s->matches < 2) s->matches++;
    have += s->w_size;
    if (s->insert > s->strstart) s->insert = s->strstart;
  }
  if (have > avail_in) have = (unsigned)avail_in;
  if (have) {
    sp_zd_read(s, s->window + s->strstart, have);
    avail_in -= have;
    s->strstart += have;
    s->insert += SP_ZD_MIN(have, s->w_size - s->insert);
  }

  /* a block through the pending buffer when the space was short of one
     worth writing */
  have = ((unsigned)(w->cnt & 7) + 42) >> 3;
  have = SP_ZD_MIN(pending_buf_size - have, SP_ZD_MAX_STORED);
  min_block = SP_ZD_MIN(have, s->w_size);
  left = (unsigned)(s->strstart - s->block_start);
  if (left >= min_block ||
      ((left || flush == SP_ZD_FINISH) && flush != SP_ZD_NO_FLUSH && avail_in == 0 && left <= have)) {
    len = SP_ZD_MIN(left, have);
    last = flush == SP_ZD_FINISH && avail_in == 0 && len == left ? 1 : 0;
    s->w = w;
    sp_zd_stored_block(s, s->window + s->block_start, len, last);
    s->block_start += len;
    sp_zlib_call_flush(c);
  }
  return last ? SP_ZD_FINISH_STARTED : SP_ZD_NEED_MORE;
}

/* One deflate() call at level 0, its avail_out the space left in the
   buffer; at FINISH the trailer follows the last block, as libz writes it
   in the call that finishes. */
static void sp_zlib_call_deflate(sp_zlib_call *c, int flush) {
  sp_zlib_deflater *d = c->d;
  sp_zd *s = d->s;
  d->last_flush = flush;
  if (sp_zlib_call_pending(c)) {
    sp_zlib_call_flush(c);
    if (c->b.avail == 0) { d->last_flush = -1; return; }
  }
  if (!d->finished && !(s->in_pos == s->in_len && flush == SP_ZD_NO_FLUSH)) {
    int st = sp_zd_deflate_stored(c, flush);
    if (st == SP_ZD_FINISH_STARTED || st == SP_ZD_FINISH_DONE) d->finished = 1;
    if (st == SP_ZD_NEED_MORE || st == SP_ZD_FINISH_STARTED) {
      if (c->b.avail == 0) d->last_flush = -1;
      return;
    }
    if (st == SP_ZD_BLOCK_DONE) {
      if (flush != SP_ZD_BLOCK) sp_zlib_deflater_end_mark(d, flush);
      sp_zlib_call_flush(c);
      if (c->b.avail == 0) { d->last_flush = -1; return; }
    }
  }
  if (flush != SP_ZD_FINISH || !d->finished || d->trailed) return;
  sp_zlib_bw_flush(&d->w);
  sp_zlib_deflater_trailer(d, d->w.o);
  d->trailed = 1;
  sp_zlib_call_flush(c);
}

/* A zstream run at level 0: deflate() until a call leaves space in the
   buffer (or the stream ends), the buffer grown after each call that
   filled it. With a block, a buffer that fills at 16384 bytes or more is
   CRuby's hand-over: the run stops there (1), to go on in the next call. */
static int sp_zlib_call_run(sp_zlib_call *c, int flush) {
  for (;;) {
    sp_zlib_call_deflate(c, flush);
    if (c->d->w.o->err) return 0;
    if (c->d->finished && c->d->trailed && sp_zlib_call_pending(c) == 0) return 0;
    if (c->b.avail > 0) return 0;
    if (c->block && c->b.len >= 16384) return 1;
    sp_zlib_obuf_grow(&c->b, c->block);
  }
}

/* Zlib.deflate / Zlib.gzip at level 0, from a new buffer as CRuby's: `o`
   already holds the zlib header, which is the first call's pending output,
   and Zlib.deflate is one zstream run with FINISH. A raw stream is
   Zlib.gzip's body: its 10-byte header is in CRuby's buffer already, and
   it is two runs in that buffer, the input with NO_FLUSH, then FINISH
   (gzfile_close). -1 when memory runs out. */
static int sp_zlib_deflate_level0(sp_zlib_out *o, const unsigned char *p, size_t n, int wbits, int kind) {
  sp_zlib_deflater d;
  memset(&d, 0, sizeof d);
  d.wbits = wbits;
  d.last_flush = -2;
  d.w.o = o;
  if (sp_zlib_deflater_encoder(&d) < 0) return -1;
  sp_zlib_call c;
  memset(&c, 0, sizeof c);
  c.d = &d;
  if (kind == SP_Z_RAW) { c.b.live = 1; c.b.len = 10; c.b.cap = 10; }
  sp_zlib_obuf_grow(&c.b, 0);
  d.s->in = p; d.s->in_len = n; d.s->in_pos = 0;
  if (kind == SP_Z_RAW) {
    if (n) (void)sp_zlib_call_run(&c, SP_ZD_NO_FLUSH);
    d.s->in_len = d.s->in_pos = 0;
    if (c.b.avail == 0) sp_zlib_obuf_grow(&c.b, 0);
  }
  (void)sp_zlib_call_run(&c, SP_ZD_FINISH);
  sp_zlib_bw_flush(&d.w);
  sp_zd_free(d.s);
  return 0;
}

/* Zlib::Deflate#deflate / #<< / #flush / #finish: one of CRuby's zstream
   runs. `src` goes through the encoder after any input a stopped run left
   (held_in), for `flush` (0 NO_FLUSH, 1 PARTIAL_FLUSH, 2 SYNC_FLUSH, 3
   FULL_FLUSH, 4 FINISH, 5 BLOCK), after what libz still owed and `prefix`
   (the header, on the first call); the trailer follows the last block.
   `block` is 1 when the Ruby call has a block: the run then stops where
   CRuby hands its buffer to the block (`stopped`), the input not read and
   the output past that point kept for the next call, which the Ruby side
   makes after the block; a block that breaks leaves them as CRuby's does.

   NULL with sp_zlib_last_code set on an error: -2 (StreamError) for a
   flush mode zlib does not have (the input is kept, as CRuby keeps it) or
   a flush after the end, -5 (BufError) for a flush with nothing to do or
   input after the end, -4 when memory runs out. Memory running out before
   the input is taken leaves the stream as it was, to be tried again; once
   it is taken, the output it made is lost, so the stream is broken and
   every later call is a StreamError rather than a stream with a hole. */
const char *sp_zlib_deflater_run(sp_RbVal dv, const char *src, sp_int flush, const char *prefix, sp_int block) {SP_GC_ROOT_STR(src); SP_GC_ROOT_STR(prefix);
  sp_zlib_err = NULL;
  sp_zlib_code = 0;
  sp_zlib_deflater *d = sp_zlib_deflater_usable(dv);
  if (!d) return NULL;
  size_t srclen = src ? sp_str_byte_len(src) : 0;
  int f = flush < 0 || flush > SP_ZD_BLOCK ? -1 : (int)flush;   /* checked before it is narrowed */
  if (f < 0) {   /* deflate() refuses it before anything; CRuby keeps the input */
    if (sp_zlib_held_add(d, (const unsigned char *)src, srclen) < 0) { sp_zlib_code = -4; sp_zlib_err = "out of memory"; return NULL; }
    sp_zlib_code = -2; sp_zlib_err = "stream error"; return NULL;
  }
  size_t held_n = d->held_len - d->held_pos;
  size_t n = held_n + srclen;
  if (d->finished && f != SP_ZD_FINISH) { sp_zlib_code = -2; sp_zlib_err = "stream error"; return NULL; }
  /* libz's ranking of flushes: one no stronger than the last, with no
     input and nothing still owed, has nothing to do */
  int old = d->last_flush;
#define SP_ZD_RANK(x) ((x) * 2 - ((x) > 4 ? 9 : 0))
  if (n == 0 && d->owed_len == 0 && f != SP_ZD_FINISH && SP_ZD_RANK(f) <= SP_ZD_RANK(old)) {
    d->last_flush = f;
    sp_zlib_code = -5; sp_zlib_err = "buffer error"; return NULL;
  }
#undef SP_ZD_RANK
  if (d->finished && n) { sp_zlib_code = -5; sp_zlib_err = "buffer error"; return NULL; }

  sp_zlib_obuf b = d->ob;
  if (block && b.live && b.avail == 0 && b.len >= 16384) {
    /* the buffer #params left full: CRuby's run starts by growing it, which
       with a block hands it over before any deflate() call; the input waits */
    if (sp_zlib_held_add(d, (const unsigned char *)src, srclen) < 0) { sp_zlib_code = -4; sp_zlib_err = "out of memory"; return NULL; }
    sp_zlib_obuf_grow(&b, 1);
    d->ob = b;
    d->stopped = 1;
    char *r = sp_str_alloc_raw(1);
    r[0] = 0;
    sp_str_set_len(r, 0);
    sp_str_mark_binary(r);
    return r;
  }
  sp_zlib_out o;
  o.p = NULL; o.len = 0; o.cap = 0; o.err = 0;
  d->w.o = &o;
  if (b.avail == 0) sp_zlib_obuf_grow(&b, block != 0);
  size_t yield_at = block ? sp_zlib_obuf_yield_at(b) : 0;
  sp_zlib_owed owed = sp_zlib_owed_take(d, &o);
  size_t plen = prefix ? sp_str_byte_len(prefix) : 0;
  if (plen) sp_zlib_out_write(&o, (const unsigned char *)prefix, plen);
  /* the input: what a stopped run left, then this call's */
  const unsigned char *in = (const unsigned char *)src;
  unsigned char *joined = NULL;
  int from_held = 0;   /* reading the held input in place */
  if (held_n && srclen) {
    joined = (unsigned char *)malloc(n);
    if (joined) { memcpy(joined, d->held_in + d->held_pos, held_n); memcpy(joined + held_n, src, srclen); }
    in = joined;
  }
  else if (held_n) { in = d->held_in + d->held_pos; from_held = 1; }
  /* nothing is taken yet: a failure here leaves the stream as it was */
  if (o.err || (held_n && srclen && !joined) || sp_zlib_deflater_encoder(d) < 0) {
    free(o.p); free(joined); d->w.o = NULL;
    sp_zlib_owed_back(d, owed);
    sp_zlib_code = -4; sp_zlib_err = "out of memory"; return NULL;
  }
  sp_zd *s = d->s;
  d->last_flush = f;
  if (!d->started && d->wrap == 1) s->check = 1;   /* after the header, libz checks the data alone */
  d->started = 1;
  d->stopped = 0;
  int tracked = 0;   /* level 0 moved the buffer call by call */
  if (d->level == 0 && (!d->finished || !d->trailed)) {
    sp_zlib_call c;
    c.d = d; c.b = b; c.sent = 0; c.block = block != 0;   /* owed and prefix are pending */
    s->in = in; s->in_len = n; s->in_pos = 0;
    if (sp_zlib_call_run(&c, f)) d->stopped = 1;
    b = c.b;
    tracked = 1;
    /* the input not read waits: read on in place when it is the held
       input, copied once otherwise */
    size_t used = s->in_pos;
    s->in = NULL; s->in_len = s->in_pos = 0;
    if (from_held) {
      d->held_pos += used;
      if (d->held_pos == d->held_len) { free(d->held_in); d->held_in = NULL; d->held_len = d->held_pos = 0; }
    }
    else if (sp_zlib_held_set(d, in + used, n - used) < 0) o.err = 1;
    if (d->stopped) yield_at = c.sent;   /* what the block gets: what libz handed over */
  }
  else if (d->level > 0 && !d->finished && !(yield_at && sp_zlib_deflater_written(d) >= yield_at)) {
    s->in = in; s->in_len = n; s->in_pos = 0;
    s->stop_at = d->level > 0 ? yield_at : 0;
    int st = sp_zlib_deflater_pass(d, in, n, f);
    s->stop_at = 0;
    if (st == SP_ZD_FINISH_DONE) {
      d->finished = 1;
      sp_zlib_bw_flush(&d->w);
      sp_zlib_deflater_trailer(d, &o);
      d->trailed = 1;
    }
    if (st == SP_ZD_BLOCK_DONE && f != SP_ZD_BLOCK &&
        sp_zlib_deflater_marker(d, &b, f, block != 0, yield_at))
      d->stopped = 1;
    /* the input not read waits for the next call: read on in place when
       it is the held input, copied once otherwise */
    size_t used = s->in_pos;
    s->in = NULL; s->in_len = s->in_pos = 0;
    if (from_held) {
      d->held_pos += used;
      if (d->held_pos == d->held_len) { free(d->held_in); d->held_in = NULL; d->held_len = d->held_pos = 0; }
    }
    else if (sp_zlib_held_set(d, in + used, n - used) < 0) o.err = 1;
  }
  else if (!d->finished && n && !from_held) {
    /* what libz still owed filled the block's buffer before the encoder
       ran: the input waits, all of it, for the next call */
    if (sp_zlib_held_set(d, in, n) < 0) o.err = 1;
  }
  free(joined);
  if (!tracked && yield_at && sp_zlib_deflater_written(d) >= yield_at) d->stopped = 1;
  size_t keep = d->stopped ? yield_at : (size_t)-1;
  const char *r = o.err ? NULL : sp_zlib_deflater_out(d, &o, keep);
  free(owed.p);
  if (!r) {
    if (o.err) free(o.p);
    d->w.o = NULL;
    d->broken = 1;
    sp_zlib_code = -4; sp_zlib_err = "out of memory"; return NULL;
  }
  if (d->stopped) d->last_flush = -1;   /* libz returned with avail_out 0 */
  if (!tracked) sp_zlib_obuf_put(&b, sp_str_byte_len(r), block != 0);
  else if (d->stopped) sp_zlib_obuf_grow(&b, 1);   /* handed to the block: a new buffer */
  d->ob = b;
  return r;
}

/* What CRuby's zstream answers from libz's stream: 0 whether the last run
   stopped for the block, 1 whether the stream is finished (its end handed
   over, not just its last block begun), 2 its checksum
   (strm->adler: the dictionary's until the first call), 3 its total_in,
   4 its data_type, 5 avail_out (the room left in CRuby's buffer), 6
   avail_in (the input libz has not read). */
sp_RbVal sp_zlib_deflater_info(sp_RbVal dv, sp_int which) {
  sp_zlib_deflater *d = sp_zlib_deflater_of(dv);
  if (!d) return sp_box_i64(0);
  if (which == 0) return sp_box_i64(d->stopped);
  if (which == 1) return sp_box_i64(d->finished && d->trailed && d->owed_len == 0);   /* the end handed over */
  if (which == 2) return sp_box_i64(d->s ? (int64_t)d->s->check : (d->wrap == 2 ? 0 : 1));
  if (which == 4) return sp_box_i64(d->s ? d->s->data_type : 2);
  if (which == 5) return sp_box_i64(d->ob.live && !d->closed ? (int64_t)d->ob.avail : 0);
  if (which == 6) return sp_box_i64((int64_t)(d->held_len - d->held_pos));
  return sp_box_i64(d->s ? (int64_t)d->s->total_in : 0);
}

/* Zlib::ZStream#avail_out=, as zstream_expand_buffer_into: a new buffer
   of `size` bytes, or room for `size` more in the one CRuby has, which
   then fills (and grows) from there. */
sp_int sp_zlib_deflater_set_avail(sp_RbVal dv, sp_int size) {
  sp_zlib_deflater *d = sp_zlib_deflater_of(dv);
  if (!d || d->closed || size < 0) return 0;
  sp_zlib_obuf *b = &d->ob;
  size_t n = (size_t)size;
  if (!b->live) { b->live = 1; b->len = 0; b->cap = n; b->avail = n; }
  else if (b->avail != n) {
    if (b->cap < b->len + n) b->cap = b->len + n;
    b->avail = n;
  }
  return 0;
}

/* Zlib::ZStream#flush_next_in: the input libz has not read (a run a block
   broke out of, or one a refused flush mode kept), handed back and
   dropped from the stream. */
const char *sp_zlib_deflater_take_in(sp_RbVal dv) {
  sp_zlib_deflater *d = sp_zlib_deflater_of(dv);
  size_t n = d ? d->held_len - d->held_pos : 0;
  char *r = sp_str_alloc_raw(n + 1);
  if (n) memcpy(r, d->held_in + d->held_pos, n);
  r[n] = 0;
  sp_str_set_len(r, n);
  sp_str_mark_binary(r);
  if (n) {
    free(d->held_in); d->held_in = NULL; d->held_len = d->held_pos = 0;
    sp_zlib_deflater_count(d);
  }
  return r;
}

/* CRuby handing its buffer back to the caller: the next call starts a new
   one. */
sp_int sp_zlib_deflater_detach(sp_RbVal dv) {
  sp_zlib_deflater *d = sp_zlib_deflater_of(dv);
  if (d) memset(&d->ob, 0, sizeof d->ob);
  return 0;
}

/* GzipWriter's header, put in CRuby's buffer ahead of the deflate output
   (zstream_append_buffer): the buffer is that long and full, so the first
   call grows it from there. */
sp_int sp_zlib_deflater_appended(sp_RbVal dv, sp_int len) {
  sp_zlib_deflater *d = sp_zlib_deflater_of(dv);
  if (!d || len <= 0) return 0;
  if (!d->ob.live) { d->ob.live = 1; d->ob.len = 0; d->ob.cap = 0; d->ob.avail = 0; }
  d->ob.len += (size_t)len;
  if (d->ob.cap < d->ob.len) d->ob.cap = d->ob.len;
  d->ob.avail = 0;
  return 0;
}

/* Zlib::Deflate#params' level, as deflateParams: when the level changes
   between stored, fast (1-3) and lazy (4-9) matching, the input so far is
   compressed and its block ended (BLOCK, no empty block after it) at the
   old level first, unless nothing was deflated yet. Answers what that
   wrote, which goes into CRuby's buffer ahead of the next output; NULL
   when memory runs out. */
const char *sp_zlib_deflater_params(sp_RbVal dv, sp_int level) {
  sp_zlib_err = NULL;
  sp_zlib_code = 0;
  sp_zlib_deflater *d = sp_zlib_deflater_usable(dv);
  if (!d) return NULL;
  int lv = sp_zd_level((int)level);
#define SP_ZD_FUNC(x) ((x) == 0 ? 0 : (x) <= 3 ? 1 : 2)
  int change = SP_ZD_FUNC(lv) != SP_ZD_FUNC(d->level);
#undef SP_ZD_FUNC
  /* past the end only the flush is refused, as libz's deflate() refuses it */
  if (d->finished && change && d->last_flush != -2) { sp_zlib_code = -2; sp_zlib_err = "stream error"; return NULL; }
  /* the flush needs CRuby's buffer: with none (handed over by the last
     call), next_out is NULL and libz's deflate() is a stream error */
  if (change && d->last_flush != -2 && !d->ob.live) { sp_zlib_code = -2; sp_zlib_err = "stream error"; return NULL; }
  sp_zlib_out o;
  o.p = NULL; o.len = 0; o.cap = 0; o.err = 0;
  d->w.o = &o;
  sp_zlib_obuf b = d->ob;
  sp_zlib_owed owed = { NULL, 0 };
  size_t keep = (size_t)-1;
  int tracked = 0;
  if (change && d->last_flush != -2) {
    /* what libz still owes goes first, and only as far as the space the
       call has; without a flush, deflateParams calls no deflate() and the
       owed output stays where it is */
    owed = sp_zlib_owed_take(d, &o);
    if (o.err || sp_zlib_deflater_encoder(d) < 0) {   /* nothing taken yet */
      free(o.p); d->w.o = NULL;
      sp_zlib_owed_back(d, owed);
      sp_zlib_code = -4; sp_zlib_err = "out of memory"; return NULL;
    }
    int old = d->last_flush;
    d->last_flush = SP_ZD_BLOCK;
    if (b.avail == 0) sp_zlib_obuf_grow(&b, 0);
    keep = b.avail;
    (void)old;
    d->s->block_mark = (size_t)-1;
    d->s->in = NULL; d->s->in_len = d->s->in_pos = 0;
    if (d->level == 0) {
      /* deflateParams is called again, the buffer grown, while the window
         holds input not written (CRuby: Z_BUF_ERROR, expand, retry) */
      sp_zlib_call c;
      c.d = d; c.b = b; c.sent = 0; c.block = 0;
      for (int k = 0; k < 64; k++) {
        if (c.b.avail == 0) sp_zlib_obuf_grow(&c.b, 0);
        sp_zlib_call_deflate(&c, SP_ZD_BLOCK);
        if (o.err || (long)d->s->strstart == d->s->block_start) break;
        sp_zlib_obuf_grow(&c.b, 0);
      }
      b = c.b;
      keep = c.sent;
      tracked = 1;
    }
    else (void)sp_zlib_deflater_pass(d, NULL, 0, SP_ZD_BLOCK);
    /* deflateParams returns once the input is in blocks, which is when the
       last block is made: what of it does not fit the space that call had
       stays libz's pending output, and the next call hands it over */
    if (d->level > 0 && d->s->block_mark != (size_t)-1) {
      sp_zlib_obuf at = b;
      sp_zlib_obuf_put(&at, d->s->block_mark, 0);
      keep = d->s->block_mark + at.avail;
    }
  }
  const char *r = o.err ? NULL : sp_zlib_deflater_out(d, &o, keep);
  free(owed.p);
  if (!r) {   /* the flushed block is lost: the stream cannot go on */
    if (o.err) free(o.p);
    d->w.o = NULL;
    d->broken = 1;
    sp_zlib_code = -4; sp_zlib_err = "out of memory"; return NULL;
  }
  if (!tracked) sp_zlib_obuf_fill(&b, sp_str_byte_len(r));   /* level 0 moved it call by call */
  d->ob = b;
  /* the new level only once the old one's output is safe; leaving level 0,
     the hash catches up with the window slides it missed (one) or starts
     empty (more), as deflateParams has it */
  if (lv != d->level) {
    if (d->s) {
      if (d->level == 0 && d->s->matches) {
        if (d->s->matches == 1) sp_zd_slide_hash(d->s);
        else sp_zd_clear_hash(d->s);
        d->s->matches = 0;
      }
      sp_zd_set_level(d->s, lv);
    }
    d->level = lv;
  }
  return r;
}

/* Zlib::Deflate#set_dictionary, as deflateSetDictionary: the dictionary's
   strings go into the window and the hash, so matches reach into it (the
   last window's worth of it when it is longer). Refused (-2) once input
   is waiting, and for a zlib stream after its first call -- `wrapped` is 1
   for a zlib stream. */
sp_int sp_zlib_deflater_dictionary(sp_RbVal dv, const char *dict, sp_int wrapped) {SP_GC_ROOT_STR(dict);
  sp_zlib_deflater *d = sp_zlib_deflater_of(dv);
  if (!d || d->closed || d->broken || d->finished) return -2;
  if (wrapped && d->started) return -2;
  if (sp_zlib_deflater_encoder(d) < 0) return -4;
  sp_zd *s = d->s;
  if (s->lookahead || (long)s->strstart != s->block_start) return -2;
  size_t n = dict ? sp_str_byte_len(dict) : 0;
  const unsigned char *p = (const unsigned char *)dict;
  /* a zlib stream's checksum takes the whole dictionary (the header names
     it); reading it into the window counts in total_in, as libz's
     read_buf does, without the checksum */
  if (wrapped) s->check = sp_zlib_adler32(s->check, p, n);
  int wrap = s->wrap;
  s->wrap = 0;
  if (n >= s->w_size) {
    if (!wrapped) { sp_zd_clear_hash(s); s->strstart = 0; s->block_start = 0; s->insert = 0; }
    p += n - s->w_size;
    n = s->w_size;
  }
  s->in = p; s->in_len = n; s->in_pos = 0;
  sp_zd_fill_window(s);
  while (s->lookahead >= SP_ZD_MIN_MATCH) {
    unsigned str = s->strstart;
    unsigned k = s->lookahead - (SP_ZD_MIN_MATCH - 1);
    do {
      SP_ZD_UPDATE_HASH(s, s->ins_h, s->window[str + SP_ZD_MIN_MATCH - 1]);
      s->prev[str & s->w_mask] = s->head[s->ins_h];
      s->head[s->ins_h] = (uint16_t)str;
      str++;
    } while (--k);
    s->strstart = str;
    s->lookahead = SP_ZD_MIN_MATCH - 1;
    sp_zd_fill_window(s);
  }
  s->strstart += s->lookahead;
  s->block_start = (long)s->strstart;
  s->insert = s->lookahead;
  s->lookahead = 0;
  s->match_length = s->prev_length = SP_ZD_MIN_MATCH - 1;
  s->match_available = 0;
  s->in = NULL; s->in_len = 0; s->in_pos = 0;
  s->wrap = wrap;
  return 0;
}

/* Zlib::Deflate#reset, as deflateReset: a new stream at the same level. */
sp_int sp_zlib_deflater_reset(sp_RbVal dv) {
  sp_zlib_deflater *d = sp_zlib_deflater_of(dv);
  if (!d) return 0;
  if (d->s) {
    sp_zd_reset(d->s);
    d->s->check = d->wrap == 2 ? 0 : 1;
    d->s->total_in = 0;
    if (d->level != 0) d->s->matches = 0;   /* deflateResetKeep keeps level 0's */
  }
  d->trailed = 0;
  free(d->held_in); d->held_in = NULL; d->held_len = d->held_pos = 0;
  d->stopped = 0;
  d->w.buf = 0; d->w.cnt = 0;
  d->broken = 0;   /* a new stream: nothing of the lost one is owed */
  free(d->owed); d->owed = NULL; d->owed_len = 0;   /* deflateReset empties pending */
  d->last_flush = -2;
  d->started = 0;
  d->finished = 0;
  memset(&d->ob, 0, sizeof d->ob);
  return 0;
}

/* Zlib::Deflate#close: the memory goes now rather than with the object. */
sp_int sp_zlib_deflater_end(sp_RbVal dv) {
  sp_zlib_deflater *d = sp_zlib_deflater_of(dv);
  if (d) { sp_zlib_deflater_release(d); d->closed = 1; }
  return 0;
}

/* Zlib::Deflate#dup, as deflateCopy: `to` (a new deflater) takes a copy of
   `from`'s state. -4 when memory runs out. */
sp_int sp_zlib_deflater_copy(sp_RbVal tov, sp_RbVal fromv) {
  sp_zlib_deflater *to = sp_zlib_deflater_of(tov), *from = sp_zlib_deflater_of(fromv);
  if (!to || !from || from->closed || from->broken) return -2;
  sp_zlib_deflater_release(to);
  sp_int cls_id = to->cls_id;
  *to = *from;
  to->cls_id = cls_id;
  to->s = NULL;
  to->held = 0;   /* what `from` holds is counted to `from` */
  to->owed = NULL; to->owed_len = 0;
  to->held_in = NULL; to->held_len = to->held_pos = 0;
  to->w.o = NULL;
  if (from->owed_len) {
    to->owed = (unsigned char *)malloc(from->owed_len);
    if (!to->owed) return -4;
    memcpy(to->owed, from->owed, from->owed_len);
    to->owed_len = from->owed_len;
  }
  if (sp_zlib_held_set(to, from->held_in + from->held_pos, from->held_len - from->held_pos) < 0) return -4;
  if (from->s) {
    sp_zd *f = from->s;
    sp_zd *s = sp_zd_new(f->level, to->wbits);
    if (!s) return -4;
    unsigned char *window = s->window, *sym_buf = s->sym_buf;
    uint16_t *prev = s->prev, *head = s->head;
    *s = *f;
    s->window = window; s->sym_buf = sym_buf; s->prev = prev; s->head = head;
    memcpy(window, f->window, f->window_size + 8);
    memcpy(prev, f->prev, f->w_size * sizeof(uint16_t));
    memcpy(head, f->head, (size_t)(f->hash_mask + 1) * sizeof(uint16_t));
    memcpy(sym_buf, f->sym_buf, (size_t)f->sym_end + 3);
    s->l_desc.dyn = s->dyn_ltree; s->l_desc.stat = s->static_ltree;
    s->d_desc.dyn = s->dyn_dtree; s->d_desc.stat = s->static_dtree;
    s->bl_desc.dyn = s->bl_tree;
    s->w = NULL; s->in = NULL; s->in_len = 0; s->in_pos = 0;
    to->s = s;
    sp_zlib_deflater_count(to);
  }
  return 0;
}

/* ------------------------------------------------------- inflate in pieces */

/* The bit of the input the reader is at. */
static size_t sp_zlib_in_bit(const sp_zlib_in *s) {
  return s->pos * 8 - (size_t)s->bitcnt;
}

static void sp_zlib_in_seek(sp_zlib_in *s, size_t bit) {
  if (bit > s->len * 8) { s->err = 1; return; }
  s->pos = bit / 8; s->bitbuf = 0; s->bitcnt = 0;
  if (bit % 8) sp_zlib_in_bits(s, (int)(bit % 8));
}

/* A stored block as far as the input has it, from the bit `*go` when that
   is inside its bytes. When the input ends first, `*go` is where the next
   bytes of the block go on from. */
static int sp_zlib_part_stored(sp_zlib_in *s, sp_zlib_out *o, size_t *go) {
  sp_zlib_in_align(s);                        /* stored blocks start byte-aligned */
  if (s->pos + 4 > s->len) { s->err = 1; s->eof = 1; return -1; }
  size_t len  = (size_t)s->src[s->pos] | ((size_t)s->src[s->pos + 1] << 8);
  size_t nlen = (size_t)s->src[s->pos + 2] | ((size_t)s->src[s->pos + 3] << 8);
  if ((len ^ 0xffff) != nlen) { s->err = 1; return -1; }
  size_t data = s->pos + 4;
  size_t from = *go ? *go / 8 : data;
  if (from < data || from > data + len || from > s->len) { s->err = 1; return -1; }
  size_t left = data + len - from;
  size_t n = s->len - from < left ? s->len - from : left;
  if (n) sp_zlib_out_write(o, s->src + from, n);
  if (o->err) return -1;
  s->pos = from + n;
  if (n < left) { *go = s->pos * 8; s->err = 1; s->eof = 1; return -1; }
  return 0;
}

/* Where the last sp_zlib_inflate_part stopped: the bit its unfinished
   block starts at (past the final block, the bit after it), the bit inside
   that block to go on from (0 for its start), and whether the final block
   ended. Read right after the call, as the error message is. */
static SP_TLS sp_int sp_zlib_part_at[3];

sp_int sp_zlib_inflate_at(sp_int which) {
  return which >= 0 && which < 3 ? sp_zlib_part_at[which] : 0;
}

/* Zlib::Inflate over a stream that comes in pieces: the raw deflate data
   in `src` as far as it goes, from the block at `bit`, or from `go` inside
   that block when an earlier call stopped there. `window` is the output
   before this call that a match may reach back into, and is not answered
   again. No wrapper: the Ruby side reads the header and checks the
   trailer. Input that ends early is not an error here, since the next
   piece continues it; NULL is a malformed stream. */
const char *sp_zlib_inflate_part(const char *src, sp_int bit, sp_int go, const char *window) {SP_GC_ROOT_STR(src);SP_GC_ROOT_STR(window);
  sp_zlib_err = NULL;
  size_t wn = window ? sp_str_byte_len(window) : 0;
  sp_zlib_in s;
  s.src = (const unsigned char *)src; s.len = src ? sp_str_byte_len(src) : 0; s.pos = 0;
  s.bitbuf = 0; s.bitcnt = 0; s.err = 0; s.eof = 0;
  sp_zlib_out o;
  o.p = NULL; o.len = 0; o.cap = 0; o.err = 0;
  if (wn) sp_zlib_out_write(&o, (const unsigned char *)window, wn);

  size_t at = bit < 0 ? 0 : (size_t)bit;
  size_t resume = go < 0 ? 0 : (size_t)go;
  int ended = 0;
  sp_zlib_in_seek(&s, at);
  while (!s.err && !o.err) {
    at = sp_zlib_in_bit(&s);
    int final = sp_zlib_in_bits(&s, 1); if (final < 0) break;
    int type  = sp_zlib_in_bits(&s, 2); if (type  < 0) break;
    int rc;
    if (type == 0) rc = sp_zlib_part_stored(&s, &o, &resume);
    else if (type == 3) { s.err = 1; break; }
    else {
      sp_zlib_huff dyn_lit, dyn_dist;
      const sp_zlib_huff *lit, *dist;
      if (type == 1) {
        sp_zlib_fixed_tables(&lit, &dist);
      } else {
        if (sp_zlib_dynamic_tables(&s, &dyn_lit, &dyn_dist) < 0) break;
        lit = &dyn_lit;
        dist = &dyn_dist;
      }
      if (resume) {
        sp_zlib_in_seek(&s, resume);
        if (s.err) { rc = -1; break; }
      }
      /* A single symbol/match decode consumes at most 15+5+15+13 = 48 bits
         (6 bytes), so when at least 16 bytes remain in `src`, EOF cannot
         occur and no per-symbol state snapshot is needed. */
      rc = 0;
      while (s.len - s.pos >= 16) {
        rc = sp_zlib_block_code(&s, &o, lit, dist);
        if (rc) break;
      }
      if (rc == 0) {
        for (;;) {
          sp_zlib_in before = s;
          rc = sp_zlib_block_code(&s, &o, lit, dist);
          if (rc < 0 && s.eof) resume = sp_zlib_in_bit(&before);
          if (rc) break;
        }
      }
    }
    if (rc < 0) break;
    resume = 0;
    if (final) { ended = 1; at = sp_zlib_in_bit(&s); break; }
  }

  if (o.err || (s.err && !s.eof)) {
    sp_zlib_err = o.err ? "out of memory" : "invalid deflate data";
    free(o.p);
    return NULL;
  }
  sp_zlib_part_at[0] = (sp_int)at;
  sp_zlib_part_at[1] = (sp_int)resume;
  sp_zlib_part_at[2] = ended;
  return sp_zlib_out_str_from(&o, wn);
}

/* ------------------------------------------------------------- checksum API */

/* the checksums are unsigned 32-bit values, past a 32-bit sp_int's range:
   answered as a boxed Integer (a Bignum there, the plain value on 64-bit) */
sp_RbVal sp_zlib_crc32_of(const char *src, sp_RbVal init) {SP_GC_ROOT_STR(src);
  size_t n = src ? sp_str_byte_len(src) : 0;
  return sp_box_i64((int64_t)sp_zlib_crc32((uint32_t)sp_unbox_i64(init), (const unsigned char *)src, n));
}

sp_RbVal sp_zlib_adler32_of(const char *src, sp_RbVal init) {SP_GC_ROOT_STR(src);
  size_t n = src ? sp_str_byte_len(src) : 0;
  return sp_box_i64((int64_t)sp_zlib_adler32((uint32_t)sp_unbox_i64(init), (const unsigned char *)src, n));
}
