# This file has no place that spinel refuses, and requires a file that
# has one.
require_relative "deep"

module Host
  def self.run(path) = Deep.run(path)

  def self.where
    [File.basename(__FILE__), File.exist?(__FILE__), __FILE__ == File.join(__dir__, "host.rb")]
  end
end
