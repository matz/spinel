# DidYouMean is there before a require, and an error class that includes
# Correctable has its corrections in detailed_message.
p defined?(DidYouMean::Correctable), defined?(DidYouMean::SpellChecker)
class NotThere < StandardError
  include DidYouMean::Correctable
  def initialize(name) = (@name = name; super("no #{name}"))
  def corrections = DidYouMean::SpellChecker.new(dictionary: %w[tagging taggings post]).correct(@name)
end
e = begin; raise NotThere, "taggingz"; rescue => x; x; end
p e.message, e.detailed_message(highlight: false), e.detailed_message(highlight: false, did_you_mean: false)
p e.detailed_message, NotThere.new("zzzzzz").detailed_message(highlight: false), e.original_message
puts e.full_message(highlight: false).lines.last(2).map { |l| l.sub(/^.*rb:\d+/, "F") }
