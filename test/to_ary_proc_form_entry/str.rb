require_relative "methods"
require_relative "transliterate"
class String
  def titleize(keep_id_suffix: false)
  end
  alias_method :titlecase, :titleize
end
