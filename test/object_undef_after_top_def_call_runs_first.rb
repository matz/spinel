# A top-level def, then `undef` of it in class Object. A call that runs
# before the undef runs the def; a call that runs after it raises.
# Each method below runs both before and after the undef.
def hi = :defined
def two(x = 2) = [:two, x]

class Early; def call = hi; def args(v) = two(v); def none = two; end
def bare = hi
lam = -> { hi }
class Object; def call2 = hi; end
o = Object.new
def o.single = hi

p Early.new.call, Early.new.args(5), Early.new.none
p bare, lam.call, Object.new.call2, o.single

class Object; undef hi; undef two; end

p((Early.new.call rescue $!.class))
p((Early.new.args(5) rescue $!.class))
p((Early.new.none rescue $!.class))
p((bare rescue $!.class))
p((lam.call rescue $!.class))
p((Object.new.call2 rescue $!.class))
p((o.single rescue $!.class))

# The undef inside a loop: the call meets it from the second run on.
def lp = :lp
class Loop; def call = lp; end
r = []
3.times do |i|
  class Object; undef lp; end if i == 1
  r << (Loop.new.call rescue :gone)
end
p r

# A def again after the undef: the call runs the new def.
def again = :old
class Again; def call = again; end
p Again.new.call
class Object; undef again; end
p((Again.new.call rescue :gone))
def again = :new
p Again.new.call
