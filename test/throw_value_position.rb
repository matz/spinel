# spinel: int64
# A throw, exit or abort in a value operand: the expression never returns,
# so the typed operand it sits in (an Integer, a Float, a String, an object)
# keeps its type and the jump runs.
require "socket"

class Socket
  OWN_CONST = 123
end

class Box
  attr_reader :v
  def initialize(v) = @v = v
end

def show(v) = v.inspect

def int_or(a) = (a[0] || throw(:x)) + 1
def int_cond(a)
  n = a[0]
  (n.nil? ? throw(:x) : n) * 2
end
def int_and(a)
  n = a[0]
  [n.nil? && throw(:x), n].inspect
end
def int_plus(a) = a[0].to_i + throw(:x)
def int_interp(a) = "v=#{a[0] || throw(:x)}"
def int_arg(a) = show(a[0] || throw(:x))
def int_elems(a) = [[a[0] || throw(:x)], { k: a[0] || throw(:x) }].inspect
def int_tail(a) = a[0] || throw(:x)
def int_two(a) = ((a[0] || throw(:x)) + (a[1] || throw(:x))).to_s
def int_if(a)
  n = a[0]
  (if n.nil? then throw(:x) else n end) + 1
end
def int_unless(a)
  n = a[0]
  (unless n then throw(:x) else n end) + 1
end
def int_modifier(a)
  n = a[0]
  v = (throw(:x) if n.nil?)
  [v, n].inspect
end
def int_assign(a)
  n = a[0]
  n ||= throw(:x)
  n + 1
end
def float_or(a) = (a[0] || throw(:x, 5)) * 2.0
def str_or(a) = (a[0] || throw(:x)) + "!"
def str_cond(a) = (a[0].nil? ? throw(:x) : a[0]) + "?"
def obj_or(a) = (a[0] || throw(:x)).v
def poly_or(a) = (a[0] || throw(:x)).to_s
def k_throw(a) = (a[0] || Kernel.throw(:x)) + 1
def k_cond(a) = (a[0].nil? ? Kernel.throw(:x, 2) : a[0]) * 2.0
def k_raise(a) = (a[0] || Kernel.raise("none")) + 1
def k_plus(a) = 1 + Kernel.throw(:x)
def in_block(a) = [0].map { |_i| (a[0] || throw(:x)) + 1 }.first
def in_lambda(a) = ->(q) { (q[0] || throw(:x)) + 1 }.call(a)
def in_catch(a) = catch(:y) { (a[0] || throw(:x)) + 1 }

def run(tag)
  puts "#{tag} #{catch(:x) { yield.inspect }.inspect}"
end

%i[int_or int_cond int_and int_plus int_interp int_arg int_elems int_tail int_two
   int_if int_unless int_modifier int_assign in_block in_lambda in_catch].each do |m|
  run("#{m} full") { send(m, [3, 4]) }
  run("#{m} empty") { send(m, []) }
end
run("k_throw full") { k_throw([3]) }
run("k_throw empty") { k_throw([]) }
run("k_cond full") { k_cond([1.5]) }
run("k_cond empty") { k_cond([]) }
run("k_plus") { k_plus([1]) }
begin
  k_raise([])
rescue => e
  puts "k_raise #{e.class} #{e.message}"
end
run("k_raise full") { k_raise([3]) }
run("float full") { float_or([1.5]) }
run("float empty") { float_or([]) }
run("str full") { str_or(["s"]) }
run("str empty") { str_or([]) }
run("str cond full") { str_cond(["s"]) }
run("str cond empty") { str_cond([]) }
run("obj full") { obj_or([Box.new(7)]) }
run("obj empty") { obj_or([]) }
run("poly full") { poly_or([1, "a"]) }
run("poly empty") { poly_or([]) }

# exit and abort leave through a rescuable SystemExit
def exit_or(a) = (a[0] || exit(3)) + 1
def abort_or(a) = (a[0].nil? ? abort("none") : a[0]) + 1
def exit_str(a) = (a[0] || exit(4)) + "!"
def attempt(tag)
  puts "#{tag} #{yield.inspect}"
rescue SystemExit => e
  puts "#{tag} exit #{e.status}"
end
attempt("exit full") { exit_or([1]) }
attempt("exit empty") { exit_or([]) }
attempt("abort full") { abort_or([1]) }
attempt("abort empty") { abort_or([]) }
attempt("exit str full") { exit_str(["s"]) }
attempt("exit str empty") { exit_str([]) }

# a parenthesised throw ending a method, and a catch whose body is a Bignum:
# the thrown value, or nil, comes back as itself
def paren_tail(n)
  return n unless n.nil?
  (throw :x)
end
def big_cond(c) = (c ? throw(:x) : 2**70) + 1
def big_val(c) = (c ? throw(:x, 5) : 2**65) * 2
def big_stmt(c)
  throw(:x) if c
  2**70 + 1
end
def rat_cond(c) = (c ? throw(:x) : Rational(1, 3)) + 1
def kernel_big(c) = (c ? Kernel.throw(:x) : 2**70) + 1
puts catch(:x) { paren_tail(4) + 1 }.inspect
puts catch(:x) { paren_tail(nil) }.inspect
puts catch(:x) { big_cond(true) }.inspect
puts catch(:x) { big_cond(false) }.inspect
puts catch(:x) { big_val(true) }.inspect
puts catch(:x) { big_val(false) }.inspect
puts catch(:x) { big_stmt(true) }.inspect
puts catch(:x) { big_stmt(false) }.inspect
puts catch(:x) { rat_cond(true) }.inspect
puts catch(:x) { rat_cond(false) }.inspect
puts catch(:x) { kernel_big(true) }.inspect

# An operand that runs before a raise, throw, exit or abort operand still
# runs, and raises first where it can: a constant read that finds nothing
# (or not yet, or a private one), an unset class variable, an
# interpolation's to_s. A value that can do neither is dropped.
class Scope
  INNER = 1
  HIDDEN = 2
  private_constant :HIDDEN
  def self.cvar = p(@@unset, raise("later"))
  def self.frob(*) = :frob
end
class Shout
  def to_s = (puts "to_s ran"; "s")
end
DEFINED = 3
def first_error(tag)
  r = catch(:t) { yield; :done }
  puts "#{tag} caught #{r.inspect}"
rescue SystemExit => e
  puts "#{tag} exit #{e.status}"
rescue NameError => e
  puts "#{tag} #{e.class}"
rescue => e
  puts "#{tag} #{e.class} #{e.message}"
end
loc = 1
first_error("missing kraise") { p(MISSING_CONST, Kernel.raise("later")) }
first_error("missing raise") { p(MISSING_CONST, raise("later")) }
first_error("missing throw") { p(MISSING_CONST, throw(:t, :thrown)) }
first_error("missing kthrow") { p(MISSING_CONST, Kernel.throw(:t, :thrown)) }
first_error("missing exit") { p(MISSING_CONST, exit(5)) }
first_error("missing abort") { p(MISSING_CONST, abort) }
first_error("missing paren") { p(MISSING_CONST, (loc; raise "y")) }
first_error("missing second") { p(loc, MISSING_CONST, raise("later")) }
first_error("missing path") { p(Scope::NOPE, raise("later")) }
first_error("missing parent") { p(NoScope::ABSENT, raise("later")) }
first_error("private path") { p(Scope::HIDDEN, raise("later")) }
first_error("top via class") { p(Scope::DEFINED, raise("later")) }
first_error("later const") { p(LATER_CONST, raise("later")) }
first_error("missing recv") { MISSING_CONST.frob(Kernel.raise("later")) }
first_error("unset cvar") { Scope.cvar }
first_error("interp") { p("#{Shout.new}", Kernel.raise("later")) }
first_error("splat") { p(*[loc], MISSING_CONST, raise("later")) }
first_error("defined") { p(DEFINED, Scope::INNER, Scope, loc, :sym, raise("later")) }
first_error("defined recv") { Scope.frob(Kernel.throw(:t, :thrown)) }
first_error("socket table") { p(Socket::NOPE_XYZ, Kernel.raise("later")) }
# ...one that leaves by a return, break or next leaves before it
def ret_kraise(c) = p((c and return 5), Kernel.raise("later"))
def ret_raise(c) = p((c and return 5), raise("later"))
def ret_recv(c) = (c and return 10).frob(Kernel.raise("later"))
def ret_kthrow(c) = p((c and return 7), Kernel.throw(:t, :thrown))
def ret_throw(c) = c ? p((c and return 7), throw(:t, :thrown)) : 1
first_error("return kraise") { p ret_kraise(true) }
first_error("return raise") { p ret_raise(true) }
first_error("return recv") { p ret_recv(true) }
first_error("return kthrow") { p ret_kthrow(true) }
first_error("return throw") { p ret_throw(true) }
first_error("break") { p([1].each { |c| p((c and break 8), Kernel.raise("later")) }) }
first_error("next") { p([1, 2].map { |c| p((c and next 9), Kernel.throw(:t, :thrown)) }) }
# ...and one that retries runs its begin again
def retry_first(fail_again)
  tries = 0
  begin
    tries += 1
    raise "first" if tries == 1
    puts "retried body ran #{tries}"
  rescue RuntimeError => e
    retry_now = e.message == "first" && !fail_again
    p((retry if retry_now), Kernel.raise("later"))
  end
end
first_error("retry") { retry_first(false) }
first_error("no retry") { retry_first(true) }
# a retry in a nested begin, and one in a block's rescue before a throw
$tries = 0
def retry_nested
  begin
    begin
      $tries += 1
      raise "inner" if $tries < 3
      :inner_done
    rescue
      p((retry if $tries < 3), Kernel.raise("later"))
    end
  rescue => e
    [:outer, e.message]
  end
end
p retry_nested, $tries
$tries = 0
p(catch(:t) do
  [1].map do |v|
    begin
      $tries += 1
      raise "b" if $tries == 1
      v * 10
    rescue
      p((retry if $tries == 1), Kernel.throw(:t, :thrown))
    end
  end
end, $tries)
# an effect kept before a Kernel.throw or Kernel.raise, in a slot that is
# typed: the arm's value never comes
def kept_sym(c) = (c ? p(puts("e"), Kernel.throw(:t, 1)) : :s)
def kept_int(c) = (c && p(puts("e"), Kernel.throw(:t, 2))) || 4
def kept_flt(c) = (c ? 1.5 : p(puts("e"), Kernel.throw(:t, 3)))
def kept_if(c)
  x = if c then p(puts("e"), Kernel.throw(:t, 4)) else 5 end
  x + 1
end
def kept_ary(c) = [1, (c ? p(puts("e"), Kernel.throw(:t, 5)) : 2)]
def kept_str(c) = "#{c ? p(puts("e"), Kernel.throw(:t, 6)) : 7}"
def kept_add(c) = (c ? p(puts("e"), Kernel.throw(:t, 7)) : 8) + 1
[false, true].each do |c|
  p [catch(:t) { kept_sym(c) }, catch(:t) { kept_int(c) }, catch(:t) { kept_flt(!c) }, catch(:t) { kept_if(c) },
     catch(:t) { kept_ary(c) }, catch(:t) { kept_str(c) }, catch(:t) { kept_add(c) }]
end
def kept_rescue(fail)
  begin
    begin
      raise "inner" if fail
      :body
    rescue
      p(puts("e"), Kernel.raise("later"))
    end
  rescue => e
    [:outer, e.message]
  end
end
p kept_rescue(false), kept_rescue(true)
# a bare raise that a subclass answers with its own method is that method's
# call, so the operands before it are an ordinary call's
class RaiseBase
  def run = p(puts("x"), raise)
  def run2 = (p(1, raise); 0)
end
class OwnRaise < RaiseBase
  def raise = 7
end
p OwnRaise.new.run, OwnRaise.new.run2
# ...and a Range literal whose ends do not compare raises first
def range_first(tag)
  yield
rescue RuntimeError
  puts "#{tag} later"
rescue StandardError
  puts "#{tag} raised first"
end
range_first("range") { p((1.."a"), Kernel.raise("later")) }
range_first("range sym") { p((:a.."b"), raise("later")) }
range_first("range ok") { p((1..2.5), ("a".."b"), (1..nil), Kernel.raise("later")) }
# a defined? of a constant a read through its scope does not find is nil
p(defined?(Scope::HIDDEN) ? 1 : "x")
p(defined?(Scope::DEFINED) ? 1 : "x")
p(defined?(Scope::INNER) ? 1 : "x")
p(defined?(Socket::NOPE_XYZ) ? 1 : "x")
p(defined?(Socket::AF_INET) ? 1 : "x")
p(defined?(Socket::OWN_CONST) ? 1 : "x")
first_error("own socket const") { p(Socket::OWN_CONST, Kernel.raise("later")) }
hidden_or = defined?(Scope::HIDDEN) ? 1 : 2
p hidden_or
LATER_CONST = 4
