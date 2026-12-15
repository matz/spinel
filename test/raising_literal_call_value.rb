# A call that passes false for a parameter that `raise ... unless` tests
# still has a value when another method can answer it, the parameter is
# written first, a splat comes before it, or a path returns before the raise

class AliasBase
  def chk_alias(p)
    raise "bad" unless p
    7
  end
  def run = chk_alias(false)
end

class AliasSub < AliasBase
  def chk_other(p) = 7
  alias chk_alias chk_other
end

p AliasSub.new.run

class ModBase
  def chk_mod(p)
    raise "bad" unless p
    7
  end
  def run = chk_mod(false)
end

module ModDef
  def self.add = define_method(:chk_mod) { |p| 8 }
end
ModDef.add

class ModSub < ModBase
  include ModDef
end

p ModSub.new.run

class Shapes
  def chk_long(p, flag)
    return 7 if flag
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    $stdout.write("")
    raise "bad" unless p
    9
  end

  def chk_write(p)
    p = true
    raise "bad" unless p
    7
  end

  def chk_default(p, q = (p = true))
    raise "bad" unless p
    8
  end

  def chk_splat(a, p, *rest)
    raise "bad" unless p
    7
  end

  def chk_return(p, flag)
    unless p
      return 7 if flag
      raise "bad"
    end
    9
  end

  def long(ok) = ok ? :rep : chk_long(false, true)
  def write(ok) = ok ? :rep : chk_write(false)
  def default(ok) = ok ? :rep : chk_default(false)
  def splat(arr) = chk_splat(*arr, false)
  def ret(ok) = ok ? :rep : chk_return(false, true)
end

s = Shapes.new
p s.long(false)
p s.write(false)
p s.default(false)
p s.splat([true, true])
p s.ret(false)
p s.long(true)
begin
  s.chk_return(false, false)
rescue => e
  p e.message
end

# The call has no value when only an unrelated class aliases the name or a
# nested def writes a local of the parameter's name: the annotated return
# type holds
class Report; end

class Checks
  def check(ok, msg)
    raise ArgumentError, msg unless ok
    true
  end

  def verify(ok, msg)
    def aux
      ok = true
      ok
    end
    raise ArgumentError, msg unless ok
    true
  end

  #: (bool) -> Report
  def find(ok) = ok ? Report.new : check(false, "none")

  #: (bool) -> Report
  def find_verified(ok) = ok ? Report.new : verify(false, "none")
end

class Unrelated
  def other = :other
  alias check other
end

p Checks.new.find(true).class
p Checks.new.find_verified(true).class
p Unrelated.new.check
begin
  Checks.new.find(false)
rescue ArgumentError => e
  p e.message
end
