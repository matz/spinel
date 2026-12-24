# a literal keyword beside a ** holding an unknown one raises
class P1; end
def t
  r = yield
  p [:ran, r.frozen?]
rescue ArgumentError, TypeError => e
  p e.message
end
o = {foo: 1}
q = {}
w = {freeze: false}
t { Time.at(5).clone(freeze: true, **o) }
t { Time.at(5).clone(**o, freeze: false) }
t { Time.at(5).clone(**o) }
t { Time.at(5).clone(**q) }
t { Time.at(5).clone(**w) }
t { "s".clone(freeze: true, **o) }
t { "s".clone(**o) }
t { "s".clone(**q) }
t { [1].clone(**o) }
t { [1].clone(freeze: true, **o) }
t { {a: 1}.clone(**o) }
t { P1.new.clone(**o) }
t { P1.new.clone(freeze: true, **o) }
t { 1.clone(**o) }
t { [1, "a"][1].clone(**o) }
t { [Time.at(2), 1][0].clone(**o) }
t { "s".clone(foo: 1) }
t { "s".clone(foo: 1, bar: 2) }
t { Time.at(5).clone(freeze: true, foo: 1) }
x = {freeze: true}
t { "s".clone(**q, **x) }
t { "s".clone(freeze: false, **x) }
t { "s".clone(**x, freeze: false) }
t { p "abc".unpack1("C", offset: 1, **q); "" }
t { p "abc".unpack1("C", offset: 1, **o); "" }
t { p "a\nb\n".lines(chomp: true, **q); "" }
t { p "a\nb\n".lines(chomp: true, **o); "" }
