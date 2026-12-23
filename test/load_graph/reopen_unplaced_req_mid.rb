require_relative "reopen_unplaced_req_first"

module ReopenUnplaced
  class Width
    def self.expand(list, by) = list.map { |v| v + by + LEVEL }
    def level = LEVEL
  end

  module Names
    def self.join(a, b) = "#{FIRST}#{a}#{b}"
  end
end
