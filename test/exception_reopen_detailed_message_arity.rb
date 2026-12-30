# Reopening a builtin exception class with positional detailed_message or
# full_message dispatches for that class, falls back to Exception's builtin
# implementation on 0 positional arguments for other exceptions, and raises
# ArgumentError on excess positional arguments (with or without keywords).
class RuntimeError
  def detailed_message(a, highlight: false) = "rt_d:#{a}:#{highlight}"
  def full_message(a, b = 0, order: :top) = "rt_f:#{a}:#{b}:#{order}"
end

p(begin; raise "boom"; rescue => e; e.detailed_message(1); end)
p(begin; raise "boom"; rescue => e; e.detailed_message(1, highlight: true); end)
p(begin; raise "boom"; rescue => e; e.full_message(1, 2, order: :bottom); end)
p(begin; raise "boom"; rescue => e; begin; e.detailed_message; rescue => ex; [ex.class.name, ex.message]; end; end)
p(begin; raise IndexError, "idx"; rescue => e; begin; e.detailed_message(1); rescue => ex; [ex.class.name, ex.message]; end; end)
p(begin; raise IndexError, "idx"; rescue => e; begin; e.detailed_message(1, highlight: false); rescue => ex; [ex.class.name, ex.message]; end; end)
p(begin; raise IndexError, "idx"; rescue => e; e.detailed_message; end)
p(begin; raise IndexError, "idx"; rescue => e; e.detailed_message(highlight: false); end)
p(begin; raise IndexError, "idx"; rescue => e; e.full_message(highlight: false, order: :bottom).include?("idx (IndexError)"); end)
