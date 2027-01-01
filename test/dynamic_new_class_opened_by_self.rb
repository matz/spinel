# `class << self` names the class its body is put on and hands it to nobody:
# a `new` on a class the analysis cannot pin (json's own) does not bind the
# initialize of a class that only opens itself so.
require "json"

module Conf
  class << self
    attr_accessor :level
  end
end

class Step
  def initialize(size) = @size = size
  def scaled = @size * Conf.level

  class << self
    def title = "step"
  end
end

path = File.join(ENV.fetch("TMPDIR", "."), "spinel_class_opened_by_self_#{Process.pid}.json")
File.write(path, "[2]")
Conf.level = JSON.load_file(path)[0].to_i
File.delete(path)
x = Step.new(3).scaled
p x, Step.title
