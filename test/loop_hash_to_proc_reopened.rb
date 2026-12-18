class Hash
  def to_proc = proc { $n += 1; raise StopIteration if $n == 3 }
end

$n = 0
h = { 1 => 2 }
p loop(&h)
p $n

class Holder
  H = { 3 => 4 }

  def initialize
    @h = { 5 => 6 }
  end

  def make = { 7 => 8 }

  def from_const = loop(&H)

  def from_ivar = loop(&@h)

  def from_call = loop(&make)
end

$n = 0
p Holder.new.from_const
p $n
$n = 0
p Holder.new.from_ivar
p $n
$n = 0
p Holder.new.from_call
p $n
