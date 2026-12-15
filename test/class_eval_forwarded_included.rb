require "forwardable"

module Recorder
  def self.record(base)
    puts base.name
  end
end

module Hooked
  extend SingleForwardable
  def self.target = Recorder
  class_eval "def_single_delegator :target, :record, :included"
end

class Client
  include Hooked
end
