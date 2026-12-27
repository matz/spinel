# A module that prepends a module which prepends others itself: all of them, front first, whatever mixes it in.
module A; def f = [:a] + super; end
module B; def f = [:b] + super; end
module P; prepend A, B; def f = [:p] + super; end
module P2; prepend P; def f = [:p2] + super; end
module P3; prepend P2; def f = [:p3] + super; end
module Z; def f = [:z]; end
class Base; def f = [:base]; def self.f = [:sbase]; end
class C1 < Base; include P2; def f = [:c] + super; end
class C2 < Base; extend P2; end
class C3 < Base; prepend P2; def f = [:c] + super; end
class C4 < Base; prepend P3; def f = [:c] + super; end
class C5 < Base; include P3; end
class C6 < Base; class << self; prepend P3; def f = [:s] + super; end; end
class C7 < Base; prepend P3 if ARGV.empty?; end
class C8 < Base; include P3 if ARGV.empty?; end
p C1.new.f, C2.f, C3.new.f, C4.new.f, C5.new.f, C6.f, C7.new.f, C8.new.f
