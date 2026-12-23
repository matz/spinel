# Kernel#gem: true the first time a gem of CRuby's is activated, false after,
# and a LoadError for a gem that is not there.
def t(n)
  puts "#{n} #{yield.inspect}"
rescue LoadError => e
  puts "#{n} LoadError #{e.class}: #{e.message[/\ACould not find '[^']*'/]}"
rescue ArgumentError => e
  puts "#{n} #{e.class}: #{e.message}"
end

class Loader
  def load(name) = gem(name)
end

t(:first) { gem "minitest" }
t(:second) { gem "minitest" }
t(:requirement) { gem "rake", ">= 0" }
t(:boot) { gem "did_you_mean" }
t(:case) { gem "Rake" }
t(:in_method) { [Loader.new.load("rexml"), Loader.new.load("rexml")] }
t(:missing) { gem "no_such_gem_here" }
t(:library_name) { gem "io/console" }
t(:core) { gem "set" }
t(:not_string) { gem :json }
begin
  gem "no_such_gem_here"
rescue LoadError => e
  p e.is_a?(LoadError), e.name
end
# a require of a gem's feature activates the gem
require "json"
require "io/console"
require "stringio"
t(:after_require) { [gem("json"), gem("io-console"), gem("stringio")] }
t(:before_require) do
  first = gem("shellwords")
  require "shellwords"
  [first, gem("shellwords")]
end
