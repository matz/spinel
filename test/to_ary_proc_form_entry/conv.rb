require_relative "str"
class Array
  def to_xml(options = {})
    require_relative "builder" unless defined?(Builder::XmlMarkup)
  end
end
