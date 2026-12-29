require "digest"
require_relative "../kit"

module Kit
  class Base
    DEFAULTS = { a: 1, "b" => [:c, nil], digest: Digest::SHA1 }
    attr_reader :options

    def self.option(name) = attr_accessor(name)

    def self.fixed(name, value)
      define_method(name) { value }
    end

    def initialize(options = {}) = @options = DEFAULTS.merge(options)

    def digest(text) = options[:digest].hexdigest(text)
    alias sum digest
  end
end
