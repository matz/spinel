# a bare name that a class-side reader and a top-level def share: the reader
# answers on a class that has it, and the def answers elsewhere
class Conf; class << self; attr_accessor :title; end; self.title = "conf"; end
class Sub < Conf; end
module Mo; class << self; attr_reader :title; end; end
class Other; end
def title = "top"
def run(k, pr) = k.class_eval(&pr)
def iev(k, pr) = k.instance_eval(&pr)
[Conf, Sub, Mo, Other].each { |k| p run(k, proc { title }), iev(k, proc { [title, self.to_s] }) }
p iev(5, proc { title }), iev("s", proc { title })
p proc { title }.call

# a call with a block, and a private reader, beside a top-level def of the name
class Blocky; class << self; attr_accessor :tint; end; end
class Bare; end
def tint(*a) = block_given? ? yield(3) : [:top, a]
def on_class(k, pr) = k.class_eval(&pr)
def on_self(o, pr) = o.instance_eval(&pr)
twice = proc { |x| x * 2 }
Blocky.tint = :blue
p on_class(Bare, proc { tint { |x| x } }), on_self(5, proc { tint(2) { |x| x + 1 } }), on_class(Bare, proc { tint(&twice) })
p on_class(Bare, proc { tint }), on_class(Bare, proc { tint(1, 2) }), on_class(Blocky, proc { tint })
p on_class(Bare, proc { begin; tint { |x| x }; rescue NameError; :rescued; end })

class Closed
  class << self
    attr_accessor :shade
    private :shade
  end
end
def shade = :top
def on_block(k, &b) = k.class_eval(&b)
on_block(Closed) { self.shade = 3; p shade }
