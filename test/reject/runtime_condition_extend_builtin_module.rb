# spinel: reject-subclass: extend of the builtin module Enumerable under a condition only the run time decides is not supported
# An extend of a builtin module under a condition the run decides left the
# class without the module's methods (E.sort refused as a method no class
# defines, where CRuby answers [1, 3]): refused.
class E
  extend Enumerable unless ARGV.any?
  def self.each = [3, 1].each { |x| yield x }
end
p E.sort
