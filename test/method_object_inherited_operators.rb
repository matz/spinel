# method(:===), !~, <=> and ! of an Integer, a Float and a Range, which the
# class takes from Object or BasicObject.
def t(name)
  print name, " "
  p yield
rescue NoMethodError, TypeError => e
  puts e.class
end

x = 6
f = 2.5
r = (1..4)
fr = (1.0..4.0)
sr = ("a".."d")

t(:int_eqq) { [x.method(:===).call(6), x.method(:===).call(2), x.method(:===).arity, x.method(:===).owner] }
t(:float_eqq) { [f.method(:===).call(2.5), f.method(:===).call(2)] }
t(:range_eqq) { [r.method(:===).call(2), r.method(:===).call(9), r.method(:===).arity, r.method(:===).owner] }
t(:float_range_eqq) { [fr.method(:===).call(2.0), fr.method(:===).call(9)] }
t(:str_range_eqq) { [sr.method(:===).call("b"), sr.method(:===).call("z")] }
t(:map) { [[2, 9].map(&r.method(:===)), [6, 2].map(&x.method(:===)), ["b"].map(&sr.method(:===))] }
t(:any) { [[9, 2].any?(&r.method(:===)), [9].any?(&r.method(:===)), [2].all?(&fr.method(:===))] }
t(:select) { [[0, 1, 5].select(&r.method(:===)), [1, 6].find(&x.method(:===))] }
t(:case_obj) { m = r.method(:===); [m === 3, m.(3), m[9]] }
t(:not) { [x.method(:!).call, r.method(:!).call, x.method(:!).owner] }
t(:spaceship) { [x.method(:<=>).call(7), f.method(:<=>).call(1), r.method(:<=>).call(r), r.method(:<=>).call(2)] }
t(:not_match_method) { m = r.method(:!~); [m.owner, m.arity] }
begin
  r.method(:!~).call(2)
rescue NoMethodError => e
  p e.name
end
