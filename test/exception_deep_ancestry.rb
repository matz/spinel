# A rescue and is_a? find an ancestor however far up it is.
class E0 < StandardError; end
class E1 < E0; end
class E2 < E1; end
class E3 < E2; end
class E4 < E3; end
class E5 < E4; end
class E6 < E5; end
class E7 < E6; end
class E8 < E7; end
class E9 < E8; end
class E10 < E9; end
class E11 < E10; end
class E12 < E11; end
class E13 < E12; end
class E14 < E13; end
class E15 < E14; end
class E16 < E15; end
class E17 < E16; end
class E18 < E17; end
class E19 < E18; end
class E20 < E19; end
class E21 < E20; end
class E22 < E21; end
class E23 < E22; end
class E24 < E23; end
class E25 < E24; end
class E26 < E25; end
class E27 < E26; end
class E28 < E27; end
class E29 < E28; end
class E30 < E29; end
class E31 < E30; end
class E32 < E31; end
class E33 < E32; end
class E34 < E33; end
class E35 < E34; end
class E36 < E35; end
class E37 < E36; end
class E38 < E37; end
class E39 < E38; end
class E40 < E39; end
begin
  raise E40, "deep"
rescue E0 => e
  p e.class, e.message, e.is_a?(E0), e.is_a?(E20), e.is_a?(KeyError)
end
begin
  raise E40
rescue => e
  p e.class
end
