# A rescued require of a library not in the build compiles under
# --strict-require beside a const_set whose name the program computes, where
# that const_set writes into a module of its own (a registry), whose
# constants are not where `rescue LoadError` in Llm looks the name up.
module Llm
  def self.available?
    require "a_library_not_in_the_build"
    true
  rescue LoadError
    false
  end
end

module Registry
  def self.define(name)
    const_set(name, "value")
  end
  define(:Item)
  define("Other")
end

p Registry.constants.sort
p Registry::Item
p Llm.available?
