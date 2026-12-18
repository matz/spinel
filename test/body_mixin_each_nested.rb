# `LIST.each { |m| ... include m ... }` in a class body where the mixin is
# nested in the block's body (a begin, a rescue, an if) or sits beside
# other statements: each module is mixed in, in order.
module T1; def t1 = 1; end
module T2; def t2 = 2; end

class A; [T1].each { |m| begin include m end }; end
p A.new.t1

class B; [T1, T2].each { |m| begin; include m; rescue; end }; end
p B.new.t1, B.new.t2, B.ancestors.take(3)

class C
  [T1, T2].each { |m| if m == T2 then include m end }
end
p C.include?(T1), C.include?(T2)

class D
  tag = "seen"
  [T1, T2].each do |m|
    p [tag, m]
    include m
    [1].each { |i| p [m, i] }
  end
end
p D.new.t2
