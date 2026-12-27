# the search for an undef through the modules of an exception class asks each
# module once, however many ways lead to it, and has no depth limit
module M0
  def method_missing(*) = 1
  undef_method :method_missing
end
module M1; include M0; end
module M2; include M1; end
module M3; include M2; end
module M4; include M3; end
module M5; include M4; end
module M6; include M5; end
module M7; include M6; end
module M8; include M7; end
module M9; include M8; end
module M10; include M9; end
module M11; include M10; end
module M12; include M11; end
module M13; include M12; end
module M14; include M13; end
module M15; include M14; end
module M16; include M15; end
module M17; include M16; end
module M18; include M17; end
module M19; include M18; end
module M20; include M19; end
module M21; include M20; end
module M22; include M21; end
module M23; include M22; end
module M24; include M23; end
module M25; include M24; end
module M26; include M25; end
module M27; include M26; end
module M28; include M27; end
module M29; include M28; end
module M30; include M29; end
module M31; include M30; end
module M32; include M31; end
module M33; include M32; end
module M34; include M33; end
module M35; include M34; end
module M36; include M35; end
module M37; include M36; end
module M38; include M37; end
module M39; include M38; end
module M40; include M39; end
module A0; end
module A1; include A0; include A0; include A0; include A0; end
module A2; include A1; include A1; include A1; include A1; end
module A3; include A2; include A2; include A2; include A2; end
module A4; include A3; include A3; include A3; include A3; end
module A5; include A4; include A4; include A4; include A4; end
module A6; include A5; include A5; include A5; include A5; end
module A7; include A6; include A6; include A6; include A6; end
module A8; include A7; include A7; include A7; include A7; end
module A9; include A8; include A8; include A8; include A8; end
module A10; include A9; include A9; include A9; include A9; end
module A11; include A10; include A10; include A10; include A10; end
module A12; include A11; include A11; include A11; include A11; end
module A13; include A12; include A12; include A12; include A12; end
module A14; include A13; include A13; include A13; include A13; end
module A15; include A14; include A14; include A14; include A14; end
module A16; include A15; include A15; include A15; include A15; end
module A17; include A16; include A16; include A16; include A16; end
module A18; include A17; include A17; include A17; include A17; end
module A19; include A18; include A18; include A18; include A18; end
module A20; include A19; include A19; include A19; include A19; end
class Base < StandardError
  def method_missing(name, *args) = "base takes #{name}"
end
class Shared < Base
  include A20
end
class Deep < Base
  include M40
end
[Shared, Deep].each do |k|
  raise k
rescue Base => e
  begin
    puts e.foo
  rescue NoMethodError => x
    puts x.class
  end
end
