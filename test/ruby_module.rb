# Ruby 4.0 toplevel ::Ruby module and its constants
p [Ruby.class, Ruby.name, Ruby.is_a?(Module), Ruby.is_a?(Class)]
p [defined?(Ruby), defined?(::Ruby), defined?(Ruby::VERSION), defined?(::Ruby::PATCHLEVEL), defined?(Ruby::NO_SUCH_CONST)]
p [Object.const_defined?(:Ruby), Ruby.const_defined?(:VERSION), Ruby.const_defined?(:PATCHLEVEL), Ruby.const_defined?(:NO_SUCH_CONST)]

p [Ruby::VERSION == RUBY_VERSION, Ruby::VERSION.equal?(RUBY_VERSION), Ruby::VERSION.frozen?]
p [Ruby::RELEASE_DATE == RUBY_RELEASE_DATE, Ruby::RELEASE_DATE.equal?(RUBY_RELEASE_DATE), Ruby::RELEASE_DATE.frozen?]
p [Ruby::REVISION == RUBY_REVISION, Ruby::REVISION.equal?(RUBY_REVISION), Ruby::REVISION.frozen?]
p [Ruby::PLATFORM == RUBY_PLATFORM, Ruby::PLATFORM.equal?(RUBY_PLATFORM), Ruby::PLATFORM.frozen?]
p [Ruby::ENGINE == RUBY_ENGINE, Ruby::ENGINE.equal?(RUBY_ENGINE), Ruby::ENGINE.frozen?]
p [Ruby::ENGINE_VERSION == RUBY_ENGINE_VERSION, Ruby::ENGINE_VERSION.equal?(RUBY_ENGINE_VERSION), Ruby::ENGINE_VERSION.frozen?]
p [Ruby::DESCRIPTION == RUBY_DESCRIPTION, Ruby::DESCRIPTION.equal?(RUBY_DESCRIPTION), Ruby::DESCRIPTION.frozen?]
p [Ruby::COPYRIGHT == RUBY_COPYRIGHT, Ruby::COPYRIGHT.equal?(RUBY_COPYRIGHT), Ruby::COPYRIGHT.frozen?]
p [Ruby::PATCHLEVEL == RUBY_PATCHLEVEL, Ruby::PATCHLEVEL == 0, Ruby::PATCHLEVEL.is_a?(Integer)]

p [Ruby.const_get(:VERSION) == RUBY_VERSION, Ruby.const_get(:PATCHLEVEL) == 0]

expected = [:COPYRIGHT, :DESCRIPTION, :ENGINE, :ENGINE_VERSION, :PATCHLEVEL, :PLATFORM, :RELEASE_DATE, :REVISION, :VERSION]
consts = Ruby.constants
p expected.all? { |c| consts.include?(c) }

begin
  Ruby::VERSION << "x"
rescue FrozenError => e
  puts "frozen: #{e.class}"
end

m = Ruby
p [m.name, m.const_defined?(:VERSION), m.const_defined?(:NO_SUCH_CONST)]
