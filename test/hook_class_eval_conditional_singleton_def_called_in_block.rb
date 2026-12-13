# A singleton def under a run-time condition in an included hook's
# class_eval block, called in that same block: the call reaches the
# method the includer's table answers (its named entry), which is emitted.
module Settings
  def self.included(base)
    base.class_eval do
      if ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
        def self.options = @options_set ? @options : :none
        def self.options=(val)
          @options_set = true
          @options = val
        end
        self.options = { a: 1 }.freeze
      end
    end
  end
end

class Links
  include Settings
end

class Other
  include Settings
end

p Links.options
p Other.options
