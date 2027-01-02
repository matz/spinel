# The arguments to these blocks are values, not code that may reopen Array.
module Other; end
Other.module_exec(1) { |n| p n }
Other.class_exec(2) { |n| p n }

module A; def who = :a; end
class Host
  M = [A].freeze
  M.each { |m| include m }
end
p Host.new.who
