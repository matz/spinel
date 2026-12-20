# The only removals are inside eval strings. Lowering a discarded
# Symbol block must not introduce its name into the source ID set.
if false
  [].map(&:dead_eval_proc_xyz)
end
begin
  class TextRemoval
    class_eval('remove_method "dead_eval_proc_xyz", :last')
  end
rescue NameError => e
  p e.name
end

# The whole text is compiled before its first statement runs.
begin
  class TextRemoval
    class_eval('remove_method "live_eval_body_xyz", :last; def body = :live_eval_body_xyz')
  end
rescue NameError => e
  p e.name
end
