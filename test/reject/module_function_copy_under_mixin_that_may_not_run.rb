# spinel: reject-subclass: M.a: a module_function where more than one def of the method may be live
# module_function of a method a prepend that may not have run stands in
# front of: CRuby copies the one the module's chain answers where the word
# runs (here M's own, 2, or P's, 1, with the prepend run), a run-time
# choice the copy does not follow.
def a = 0
module P
  def a = 1
end
module M
  def a = 2
  prepend P if ARGV.size > 99
  module_function :a
end
p M.a
