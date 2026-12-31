# Spinel has no error_highlight package.
# The NameError spans the walker records for Exception#detailed_message.
module ErrorHighlight
  VERSION = "0.7.2.fluxpinel"

  module Walker__
    native_func :spot, [:any, :int], :any, "fx_error_spot"
  end
  private_constant :Walker__

  def self.spot(obj, **opts)
    raise TypeError, "Exception is expected" unless Exception === obj
    return unless NameError === obj && opts.fetch(:point_type, :name) == :name
    first = obj.backtrace_locations&.first
    loc = opts[:backtrace_location]
    return unless first && (!loc || loc.equal?(first))

    mark = Walker__.spot(obj, loc ? 1 : 0)
    return unless mark
    line, from, to, text = mark
    lines = text.lines
    snippet = lines[line - 1]
    return unless snippet&.ascii_only?
    {
      first_lineno: line,
      first_column: from,
      last_lineno: line,
      last_column: to,
      snippet: snippet.end_with?("\n") ? snippet : snippet + "\n",
      script_lines: lines,
    }
  end
end
