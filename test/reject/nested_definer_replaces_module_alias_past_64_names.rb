# a nested define_method that replaces an included module attr_reader
# reached through more than 64 distinct alias target names
module M0; attr_reader :a70; end
module M1; include M0; alias a69 a70; end
module M2; include M1; alias a68 a69; end
module M3; include M2; alias a67 a68; end
module M4; include M3; alias a66 a67; end
module M5; include M4; alias a65 a66; end
module M6; include M5; alias a64 a65; end
module M7; include M6; alias a63 a64; end
module M8; include M7; alias a62 a63; end
module M9; include M8; alias a61 a62; end
module M10; include M9; alias a60 a61; end
module M11; include M10; alias a59 a60; end
module M12; include M11; alias a58 a59; end
module M13; include M12; alias a57 a58; end
module M14; include M13; alias a56 a57; end
module M15; include M14; alias a55 a56; end
module M16; include M15; alias a54 a55; end
module M17; include M16; alias a53 a54; end
module M18; include M17; alias a52 a53; end
module M19; include M18; alias a51 a52; end
module M20; include M19; alias a50 a51; end
module M21; include M20; alias a49 a50; end
module M22; include M21; alias a48 a49; end
module M23; include M22; alias a47 a48; end
module M24; include M23; alias a46 a47; end
module M25; include M24; alias a45 a46; end
module M26; include M25; alias a44 a45; end
module M27; include M26; alias a43 a44; end
module M28; include M27; alias a42 a43; end
module M29; include M28; alias a41 a42; end
module M30; include M29; alias a40 a41; end
module M31; include M30; alias a39 a40; end
module M32; include M31; alias a38 a39; end
module M33; include M32; alias a37 a38; end
module M34; include M33; alias a36 a37; end
module M35; include M34; alias a35 a36; end
module M36; include M35; alias a34 a35; end
module M37; include M36; alias a33 a34; end
module M38; include M37; alias a32 a33; end
module M39; include M38; alias a31 a32; end
module M40; include M39; alias a30 a31; end
module M41; include M40; alias a29 a30; end
module M42; include M41; alias a28 a29; end
module M43; include M42; alias a27 a28; end
module M44; include M43; alias a26 a27; end
module M45; include M44; alias a25 a26; end
module M46; include M45; alias a24 a25; end
module M47; include M46; alias a23 a24; end
module M48; include M47; alias a22 a23; end
module M49; include M48; alias a21 a22; end
module M50; include M49; alias a20 a21; end
module M51; include M50; alias a19 a20; end
module M52; include M51; alias a18 a19; end
module M53; include M52; alias a17 a18; end
module M54; include M53; alias a16 a17; end
module M55; include M54; alias a15 a16; end
module M56; include M55; alias a14 a15; end
module M57; include M56; alias a13 a14; end
module M58; include M57; alias a12 a13; end
module M59; include M58; alias a11 a12; end
module M60; include M59; alias a10 a11; end
module M61; include M60; alias a9 a10; end
module M62; include M61; alias a8 a9; end
module M63; include M62; alias a7 a8; end
module M64; include M63; alias a6 a7; end
module M65; include M64; alias a5 a6; end
module M66; include M65; alias a4 a5; end
module M67; include M66; alias a3 a4; end
module M68; include M67; alias a2 a3; end
module M69; include M68; alias a1 a2; end
module M70; include M69; alias a0 a1; end
class Base
  include M70
  def initialize
    @a70 = 25
  end
  define_singleton_method(:install) { define_method(:a0) { 7 } }
end
class Items < Base
  install
end
p Base.new.a0, Items.new.a0
