module M0; def x0; end; end
module M1; end
module M2; end
module M3; end
module M4; end
module M5; end
module M6; end
module M7; end
module M8; end
module M9; end
module M10; end
module M11; end
module M12; end
module M13; end
module M14; end
module M15; end
module M16; end
module M17; end
module M18; end
module M19; end
module M20; end
module M21; end
module M22; end
module M23; end
module M24; end
module M25; end
module M26; end
module M27; end
module M28; end
module M29; end
module M30; end
module M31; end
module M32; end
module M33; end
module M34; end
module M35; end
module M36; end
module M37; end
module M38; end
module M39; end
module M40; end
module M41; end
module M42; end
module M43; end
module M44; end
module M45; end
module M46; end
module M47; end
module M48; end
module M49; end
module M50; end
module M51; end
module M52; end
module M53; end
module M54; end
module M55; end
module M56; end
module M57; end
module M58; end
module M59; end
module M60; end
module M61; end
module M62; end
module M63; def x63; end; end
module Outer
  include M0, M1, M2, M3, M4, M5, M6, M7,
          M8, M9, M10, M11, M12, M13, M14, M15,
          M16, M17, M18, M19, M20, M21, M22, M23,
          M24, M25, M26, M27, M28, M29, M30, M31,
          M32, M33, M34, M35, M36, M37, M38, M39,
          M40, M41, M42, M43, M44, M45, M46, M47,
          M48, M49, M50, M51, M52, M53, M54, M55,
          M56, M57, M58, M59, M60, M61, M62, M63
  def local; end
end
p Outer.instance_methods.sort
p Outer.instance_methods(false)
