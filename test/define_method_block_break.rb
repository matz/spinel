# break in a define_method / define_singleton_method block leaves the
# method, as a lambda's does.
class Base
  define_method(:w) { |v| break 0 if ARGV.size > 99; v * 2 }
  define_method(:x) { |v| break v + 100 if v > 1; v * 2 }
  define_method(:y) { |v| [1, 2, 3].each { |e| break if e > v }; v }
  define_method(:z) { |v| i = 0; while i < 10; i += 1; break if i > v; end; i }
  define_singleton_method(:s) { |v| break :b if v; :n }
end
p Base.new.w(3)
p Base.new.x(3), Base.new.x(1)
p Base.new.y(1)
p Base.new.z(4)
p Base.s(1), Base.s(nil)
o = Object.new
o.define_singleton_method(:q) { |a| break { a: a } if a; :n }
p o.q(1), o.q(nil)
