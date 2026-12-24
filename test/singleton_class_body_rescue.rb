# A `class << X` body with its own rescue, else or ensure clause runs its
# statements and defines its methods, as with a begin written inside it.
Row = Struct.new(:x)
class << Row
  p Row.public_send(:saved, 4)
rescue NoMethodError => e
  p e.name
end
class Row
  class << self
    def z = 3
    p :in_body
    raise ArgumentError, "bad" if ARGV.empty?
    p :not_here
  rescue ArgumentError => e
    p e.message
    def w = 5
  else
    p :no_else
  ensure
    p :ens
  end
end
p Row.z, Row.w
class << Row
  def v = 7
ensure
  p :ens2
end
p Row.v
