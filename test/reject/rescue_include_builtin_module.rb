# spinel: reject-subclass: include of the builtin module Comparable in code of a class or module body that may not run
# An include of a builtin module in a rescued begin of a module body, after
# a statement that may raise: refused, as the module's includers would
# answer as if it had run.
module Ord
  begin
    raise "no" if ARGV.empty?
    include Comparable
  rescue
  end
end
class Item
  include Ord
  def <=>(o) = 0
end
p Item.new == Item.new
