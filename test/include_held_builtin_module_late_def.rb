# An include of a builtin module the class's ancestry holds already
# (Kernel in String, Comparable in String) changes nothing, run or not:
# a call ahead of a later def of the name still runs the builtin's.
class Other
end
def cmp(v) = v <=> "zzz"
def up(s) = s.upcase

p cmp([+"abc", Other.new][0])
p cmp(+"abc")
p up(+"abc")

class String
  define_method(:<=>) { |_other| 23 }
  include Kernel if ARGV.size > 99
  include Comparable if ARGV.size > 99
end
p cmp(+"abc")

class String
  def upcase = :own
  include Kernel
end
p up(+"abc")
