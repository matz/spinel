# a reopened ::Ruby lists each name once, errno names included
module Ruby
  VERSION = "custom"
  ENOENT = 1
  EXTRA = 2
end

[Ruby.constants, Ruby.constants(false)].each do |names|
  p [names.count(:VERSION), names.count(:ENOENT), names.count(:EXTRA), names.count(:ENGINE)]
end
p [Ruby::VERSION, Ruby::ENOENT, Ruby::EXTRA]

# a guard for an older Ruby keeps the builtin value
module Ruby
  ENGINE = "other" unless const_defined?(:ENGINE)
  RELEASE_DATE = "other" unless defined?(RELEASE_DATE)
  def self.engine = ENGINE
end
unless defined?(Ruby)
  module Ruby
    PLATFORM = "other"
  end
end
m = Ruby
p [Ruby.engine == RUBY_ENGINE, m::RELEASE_DATE == RUBY_RELEASE_DATE, Ruby::PLATFORM == RUBY_PLATFORM]
p [Ruby.ancestors, Ruby.include?(Kernel), Ruby < Kernel, Ruby.singleton_methods]
begin
  Ruby.no_such_method
rescue NoMethodError => e
  puts e.message
end
