# spinel: reject-subclass: extend of the builtin module Enumerable in code of a class or module body that may not run
# An extend of a builtin module in an iterator's block of a class body: the
# class's singleton side would answer the module's methods as if it had
# run: refused.
class Registry
  [].each { extend Enumerable }
  def self.each = yield(1)
end
p((Registry.map { _1 } rescue $!.class))
