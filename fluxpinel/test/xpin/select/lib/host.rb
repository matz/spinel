# This file has no place that spinel refuses, and requires a file that
# has one. The require has `__dir__` in its path: spinel resolves it when
# it compiles, and it must find the copy of that file.
require File.join(__dir__, "deep")

module Host
  def self.run(path) = Deep.run(path)

  def self.where
    [File.basename(__FILE__), File.exist?(__FILE__), __FILE__ == File.join(__dir__, "host.rb")]
  end
end
