module Finder
  def collect_concat = "cc-mod"
  def find_all = "find-mod"
end
class Array; include Finder; end
p [[1], [2]].find_all
p [[1], [2]].collect_concat
