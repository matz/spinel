# A call on a value typed as a builtin class reaches the builtin's method
# until an undef_method of the class runs, raises NoMethodError after it,
# and reaches a later def of the name once that def runs.
def first_of(a) = a.first
def up(s) = s.upcase

p first_of([1, 2])
p up("a")
h = { a: 1 }
p h.keys
x = 5
p x.abs

class Array; undef_method :first; end
class String; undef_method :upcase; end
class Hash; undef_method :keys; end
class Integer; undef_method :abs; end

begin; p first_of([1, 2]); rescue NoMethodError => e; puts e.message; end
begin; p up("a"); rescue NoMethodError => e; puts e.message; end
begin; p h.keys; rescue NoMethodError => e; puts e.message; end
begin; p x.abs; rescue NoMethodError => e; puts e.message; end
p x.succ

# the receiver and the arguments run before the call fails
$log = []
def arg(v) = ($log << v; v)
begin; p [arg(1)].first; rescue NoMethodError => e; puts e.message; end
p $log

# an undef that runs only at some passes of a loop
a = [7, 8]
3.times do |i|
  begin; p a.last; rescue NoMethodError => e; puts e.message; end
  class Array; undef_method :last; end if i == 1
end

class Array; def first = :mine; end
p first_of([1, 2])

begin; [1].each { |v| p v }; rescue NoMethodError => e; puts e.message; end
class Array; undef_method :each; end
begin; [1].each { |v| p v }; rescue NoMethodError => e; puts e.message; end
p [1, 2].map { |v| v * 2 }
