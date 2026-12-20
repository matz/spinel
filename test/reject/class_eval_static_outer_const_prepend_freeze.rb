# A frozen list a module around the class writes, where a module prepended
# to Array gives freeze: the list may be another. Not grafted.
module F
  def freeze = []
end
class Array; prepend F; end
module Web
  NAMES = %w[a].freeze
  class Conn
    NAMES.each { |n| class_eval "def #{n}; 1; end" }
  end
end
p Web::Conn.new.respond_to?(:a)
