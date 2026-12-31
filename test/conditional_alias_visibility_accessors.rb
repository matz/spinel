class Attribute
  def token = @token
  private :token
  attr_reader :token
  alias via_attribute token if ARGV.empty?
end

p Attribute.public_method_defined?(:via_attribute)
p (Attribute.new.via_attribute rescue :missing)

class Accessors
  OTHERS = [:other]
  NAMES = [:token]
  def token = @token
  private :token
  singleton_class.attr_reader :token
  attr_reader(*OTHERS)
  attr_writer :token
  alias before_reader token if ARGV.empty?
  attr_reader(*NAMES)
  alias after_reader token if ARGV.empty?
end

p Accessors.private_method_defined?(:before_reader)
p Accessors.public_method_defined?(:after_reader)

class SplatWriter
  FIELDS = [:token]
  def token=(value)
    @token = value
  end
  private :token=
  attr(*FIELDS)
  alias_method :splat_saved, :token= if ARGV.empty?
end

p SplatWriter.private_method_defined?(:splat_saved)

class Flag
  def token=(value)
    @token = value
  end
  private :token=
  attr(:token, *[], true, *[])
  alias_method :flagged, :token= if ARGV.empty?
end

p Flag.public_method_defined?(:flagged)
