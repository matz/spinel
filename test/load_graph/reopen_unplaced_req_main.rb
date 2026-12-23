# An autoload of a computed path leaves the files required after it in
# regions of their own, which the walk reaches out of run order. A nested
# class (and module) several of those files reopen is still one class: its
# constants, its singleton methods and its instance methods are shared.
module ReopenUnplaced
  dir = File.expand_path(__dir__)
  %w[].each { |n| autoload n, File.join(dir, n.downcase) }
end

require_relative "reopen_unplaced_req_mid"

module ReopenUnplaced
  class Width
    TABLE = expand([1, 2], 1)
    def self.of(s) = TABLE.sum + s.size + LEVEL
  end

  module Names
    ALL = [FIRST, join("b", "c")]
  end
end

p ReopenUnplaced::Width::TABLE
p ReopenUnplaced::Width.of("ab")
p ReopenUnplaced::Width.new.level
p ReopenUnplaced::Names::ALL
p ReopenUnplaced::Width.name
p ReopenUnplaced.constants.sort
