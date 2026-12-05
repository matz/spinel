# `send(*args, &b)` with a name only the run time knows, in a program
# that spells a Kernel function's name (throw, catch, exit, abort,
# at_exit): the function's arm spreads the rest of the splat and takes
# the block, as the program's own method's arm does.
def five = 5
def call(*args, &b) = send(*args, &b)
def call2(*args, &b) = __send__(*args, &b)
def call3(*args, &b) = send(args[0], &b)
p call(:five)
p call2(:five)
p call3(:five)
p call(:five) { }
call(:at_exit) { p :bye }
p [:throw, :catch, :exit, :abort, :at_exit]
p "throw"

class Foo
  def size = 5
  def call(m, *args, &b) = public_send(m, *args, &b)
end
p Foo.new.call(:size)

class Object
  def try(*args, &block)
    if args.empty? && block_given?
      block.arity == 0 ? instance_eval(&block) : yield(self)
    elsif respond_to?(args.first)
      public_send(*args, &block)
    end
  end
end
p "abc".try(:size)
p "abc".try(:upcase)
p nil.try(:size)
