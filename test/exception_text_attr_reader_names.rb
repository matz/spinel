# Which classes are exceptions is found by path and scope: classes that share
# a last name with an exception class, names that would run in a circle by
# their last names, and the order method_added sees.
class Node; end
class Leaf < Node; end
module M0
  class Node < ::Leaf; end
end
module M1
  class Node < ::Leaf; end
end
module N0
  class Leaf < ::Node
    attr_reader :message
    def initialize = @message = "leaf"
  end
end
module N1
  class Leaf < ::Node; end
end
p N0::Leaf.new.message

module App
  class Error < StandardError; end
  module Db
    class Miss < Error
      attr_reader :message
      def initialize(m) = @message = "miss #{m}"
    end
    class Error < App::Error; end
    class Late < Error
      attr_reader "message", :code
      def initialize(m) = @message = "late #{m}"
    end
  end
end

module Plain
  class Error
    attr_accessor :message, :cause
  end
  class KeyError
    attr_reader :message
    def initialize = @message = "key"
  end
end

class Client < Struct.new(:a)
  class Error < StandardError
    attr_reader :message
    def initialize(m) = @message = "client #{m}"
  end
end

[App::Db::Miss, App::Db::Late, Client::Error].each do |k|
  raise k, "a"
rescue => e
  p e.message
end

x = Plain::Error.new
x.message = 3
x.cause = 4
p x.message, x.cause, Plain::KeyError.new.message

class Order < StandardError
  def self.method_added(name) = p(name)
  attr_accessor :a, :message, :b
  attr_reader :cause, :code
end
