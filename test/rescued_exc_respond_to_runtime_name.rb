# respond_to? of a run-time name on a rescued exception answers by the
# exception's class of the program, its own and inherited names.
class WidgetError < StandardError
  def label = "w"
  private def hidden = 1
end
class SubWidget < WidgetError
  def extra = 2
end
[WidgetError, SubWidget, ArgumentError].each do |k|
  begin
    raise k
  rescue => e
    names = [:label, :extra, :hidden, :message, :nope]
    p names.map { |s| e.respond_to?(s) }
    p e.respond_to?(names[2], true)
  end
end
p WidgetError.new.respond_to?(s = :label)
