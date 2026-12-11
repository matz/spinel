# A break in a super call's block leaves the super call with its value: the
# call answers it and the rest of the method above does not run.
class SA; def m; yield; puts "after"; :a; end; end
class SB < SA; def m = super() { break 7 }; end
p SB.new.m
class SB2 < SA; def m; super() { break }; puts 1; :b; end; end
p SB2.new.m
class SB3 < SA; def m = [1, 2].map { |x| super() { break x * 3 } }; end
p SB3.new.m
class SB4 < SA; def m = [1, 2].each { |x| super() { break x * 3 } }; end
p SB4.new.m

# zsuper with arguments, a break taken or not, next beside it
class EA; def m(a); a.each { |x| yield x }; :a; end; end
class EB < EA; def m(a); r = super { |x| break x * 10 if x > 1 }; [r, :b]; end; end
p EB.new.m([1, 2, 3]), EB.new.m([1])
class MA; def m(a); a.map { |x| yield x }; end; end
class MB < MA; def m(a) = super { |x| next :n if x == 1; break :b if x == 3; x }; end
p MB.new.m([1, 2]), MB.new.m([1, 2, 3])

# in a while, as an operand, as a receiver, with String, Float and boxed values
class WA; def m; yield; :a; end; end
class WB < WA; def m; i = 0; r = nil; while i < 3; i += 1; r = super { break i * 2 if i > 1 }; end; [i, r]; end; end
p WB.new.m
class IA; def m(f); yield; 5; end; end
class IB < IA; def m(f) = super { break 9 if f } + 1; end
p IB.new.m(true), IB.new.m(false)
class RA; def m(f); yield; [1, 2, 3]; end; end
class RB < RA; def m(f) = super { break [9] if f }.size; end
p RB.new.m(true), RB.new.m(false)
class TA; def m; yield; "plain"; end; end
class TB < TA; def m(f) = super() { break "b#{f}" if f } + "!"; end
p TB.new.m(1), TB.new.m(nil)
class FA; def m; yield; "str"; end; end
class FB < FA; def m(f) = super() { break 1.5 if f }; end
p FB.new.m(true), FB.new.m(false)

# a parent that calls the block as a proc, one with ensure, a class method,
# a module's method, a super block inside a super block, a lambda around it
class PA; def m(&b); b.call(1); :a; end; end
class PB < PA; def m = super { |x| break x + 40 }; end
p PB.new.m
class NA; def m; begin; yield; ensure; puts "ens"; end; :a; end; end
class NB < NA; def m = super() { break :x }; end
p NB.new.m
class CA; def self.m; yield; :a; end; end
class CB < CA; def self.m = super() { break :cm }; end
p CB.m
module XA; def m; yield; :a; end; end
class XB; include XA; def m = super() { break :mod }; end
p XB.new.m
class LA; def m; yield; :a; end; end
class LB < LA; def m; super { yield; break :b1 }; end; end
class LC < LB; def m = super() { break :c1 }; end
p LC.new.m, LB.new.m { }
class KB < LA; def m; l = -> { super() { break :lb } }; [l.call, :after]; end; end
p KB.new.m

# a raise in the block still reaches the rescue around the super
class GA; def m(a); a.each { |x| yield x }; :a; end; end
class GB < GA
  def m(a)
    begin
      super { |x| raise "boom" if x == 2; break "s#{x}" if x == 3 }
    rescue => e
      e.message
    end
  end
end
p GB.new.m([1, 3]), GB.new.m([1, 2, 3]), GB.new.m([1])

# a super that reaches a builtin method answers the break value too
module IncM; end
class IncA
  include IncM
  def self.include?(m)
    x = super { break 7 }
    x
  end
end
class IncB
  include IncM
  def self.include?(m) = super { break true }
end
p IncA.include?(IncM), IncB.include?(IncM)
