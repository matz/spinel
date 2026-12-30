module Codec
  Reader_later = :user

  class Reader
    def initialize(text, sep)
      @text = text
      @sep = sep
    end

    def read = @text.split(@sep)
    def self.kind = "plain"
  end

  class Fault < StandardError
    def message = "plain fault: #{super}"
  end

  module Sizes
    def self.of(x) = x.size
  end

  # a K of another module stays that module's
  module Strict
    class Reader
      def self.kind = "strict"
    end
    def self.kind = Reader.kind
  end

  def self.read(text, sep) = Reader.new(text, sep).read
  def self.kind = Reader.kind
  def self.size(x) = Sizes.of(x)

  def self.check(x)
    raise Fault, "odd" if x.odd?
    x
  end

  def self.safe(x)
    check(x)
  rescue Fault => e
    "#{e.class}: #{e.message}"
  end
end

def quick! = require_relative("const_later_alias_beside_class_lib/quick")

def report
  p Codec.read("a,b", ",")
  p Codec.kind, Codec::Reader.kind, ::Codec::Reader.name
  p Codec::Strict.kind, Codec::Strict::Reader.kind
  p Codec.size([1, 2, 3])
  p Codec.safe(2), Codec.safe(3)
  p Codec::Reader.new("x-y", "-").is_a?(Codec::Reader)
  p Codec::Reader_later, Codec.constants.sort
end

report
quick!
report
p Codec::Quick::Reader.new("x-y", "-").is_a?(Codec::Reader)
