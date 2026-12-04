# A class-body macro's guard reads a constant of the program's: an Array
# literal (frozen or not) written once, which no code that may run before
# the call changes -- every other use before it is a read-only method's
# receiver (`each` as a statement, `size`), and a `<<` after the calls is
# the run time's. The guard decides at compile time, and a name it
# reserves defines nothing, as in CRuby.
RESERVED = %w[@type @id].freeze
RESERVED.each { |r| r }
RESERVED.size
class Base
  def self.config_param(name, type = :string, **kwargs)
    @defaults ||= {}
    @defaults[name] = kwargs[:default]
    attr_accessor(name) unless kwargs[:skip_accessor] || RESERVED.include?(name.to_s)
  end
  def self.defaults = @defaults
end
class Plugin < Base
  config_param :tag
  config_param :port, :integer, default: 24224
  config_param :@type, default: "x"
end
pl = Plugin.new
pl.tag = "t"; pl.port = 1
puts pl.tag, pl.port
p pl.respond_to?(:"@type")
p Plugin.defaults
p RESERVED.frozen?
