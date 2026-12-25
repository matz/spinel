# A respond_to_missing? the program defines where only the run time tells
# whether its branch ran: respond_to? on a class value asks the reopened
# Class's once the branch has run, and a reopened Module's on a builtin
# module value.
$unset = ENV["SPINEL_TEST_UNSET_VARIABLE"]
class R; end
def check = R.respond_to?(:absent)
unless $unset
  class Class
    def respond_to_missing?(name, include_private) = name == :absent || name == :zz
  end
end
p check, R.respond_to?(:zz), R.respond_to?(:yy)
class Module
  def respond_to_missing?(name, include_private) = name == :mm
end
p Comparable.respond_to?(:mm), Comparable.respond_to?(:zz)
