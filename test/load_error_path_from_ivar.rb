# LoadError#path answers the @path a program sets on a LoadError it
# builds, as CRuby's reader does, before and after the raise.
e = LoadError.new("cannot load such file -- optional_codec")
p e.path
e.instance_variable_set(:@path, "optional_codec")
p e.path
begin
  raise e
rescue LoadError => err
  p err.path
  p err.path == "optional_codec"
end

class AdapterNotFound < LoadError; end
a = AdapterNotFound.new("no adapter")
a.instance_variable_set(:@path, "adapters/#{ARGV.size}")
begin
  raise a
rescue LoadError => err
  p [err.class, err.path, err.message]
end

# one with no @path still answers nil
begin
  raise LoadError, "plain"
rescue LoadError => err
  p err.path
end

# a subclass that sets @path in its own initialize
class MissingGem < LoadError
  def initialize(name)
    super("cannot load such file -- #{name}")
    @path = name
  end
end
begin
  raise MissingGem.new("pg")
rescue LoadError => err
  p [err.message, err.path]
end
