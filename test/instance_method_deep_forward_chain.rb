# Visibility-only entries must not consume the method version budget.
class A0
  def foo = :old
end
class A1 < A0; private :foo; end
class A2 < A1; public :foo; end
class A3 < A2; private :foo; end
class A4 < A3; public :foo; end
class A5 < A4; private :foo; end
class A6 < A5; public :foo; end
class A7 < A6; private :foo; end
class A8 < A7; public :foo; end
class A9 < A8; private :foo; end
class A10 < A9; public :foo; end
class A11 < A10; private :foo; end
class A12 < A11; public :foo; end
class A13 < A12; private :foo; end
class A14 < A13; public :foo; end
class A15 < A14; private :foo; end
class A16 < A15; public :foo; end
class A17 < A16; private :foo; end
class A18 < A17; public :foo; end
class A19 < A18; private :foo; end
class A20 < A19; public :foo; end
class A21 < A20; private :foo; end
class A22 < A21; public :foo; end
class A23 < A22; private :foo; end
class A24 < A23; public :foo; end
class A25 < A24; private :foo; end
class A26 < A25; public :foo; end
class A27 < A26; private :foo; end
class A28 < A27; public :foo; end
class A29 < A28; private :foo; end
class A30 < A29; public :foo; end
class A31 < A30; private :foo; end
class A32 < A31; public :foo; end
class A33 < A32; private :foo; end
class A34 < A33; public :foo; end
class A35 < A34; private :foo; end
class A36 < A35; public :foo; end
class A37 < A36; private :foo; end
class A38 < A37; public :foo; end
class A39 < A38; private :foo; end
class A40 < A39; public :foo; end
class A41 < A40; private :foo; end
class A42 < A41; public :foo; end
class A43 < A42; private :foo; end
class A44 < A43; public :foo; end
class A45 < A44; private :foo; end
class A46 < A45; public :foo; end
class A47 < A46; private :foo; end
class A48 < A47; public :foo; end
class A49 < A48; private :foo; end
class A50 < A49; public :foo; end
class A51 < A50; private :foo; end
class A52 < A51; public :foo; end
class A53 < A52; private :foo; end
class A54 < A53; public :foo; end
class A55 < A54; private :foo; end
class A56 < A55; public :foo; end
class A57 < A56; private :foo; end
class A58 < A57; public :foo; end
class A59 < A58; private :foo; end
class A60 < A59; public :foo; end
class A61 < A60; private :foo; end
class A62 < A61; public :foo; end
class A63 < A62; private :foo; end
class A64 < A63; public :foo; end
class A65 < A64; private :foo; end
k = ARGV.empty? ? A65 : A0
read = -> { k.instance_method(:foo) }
saved = read.call
p saved.owner
class A0
  def foo = :new
end
obj = k.new
p read.call.owner, saved.bind_call(obj), read.call.bind_call(obj)
