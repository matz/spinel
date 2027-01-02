# The arguments to these blocks are values, not code that may reopen Array.
module Other; end
Other.module_exec(1) { |n| p n }
Other.class_exec(2) { |n| p n }

module A; def who = :a; end
class Host
  class << self
    def each; end
  end
  module_exec(7) { |n| p n }
  self.class_exec(8) { |n| p n }
  M = [A].freeze
  M.each { |m| include m }
end
p Host.new.who
