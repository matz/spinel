# c-scale: 1.1
# json's load takes an optional proc, whose to_proc it calls. A Symbol passed
# to another class's own load was counted as that proc (1.28; an application
# went from 96 MB of C to 282).
require "json"
class Pages
  def self.load(rel, at) = [rel, at]
end
def at(m, r, s) = m.load(r, s)
p at(Pages, [1, 2], "after")
p at(Pages, [1, 2], :after) #+
p JSON.load("[1]", nil)
