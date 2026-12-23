# String#gsub! with a splatted replacement and a forwarded block parameter,
# in methods of a module reached by a run-time name, where no caller gives
# a block.
module Edit
  def behavior
    :invoke
  end

  def replace_in(text, flag, *args, &block)
    return unless behavior == :invoke
    replace(text, flag, args, &block)
  end

  def replace(text, flag, args, &block)
    copy = String.new(text)
    copy.gsub!(flag, *args, &block)
    puts copy
  end
end



class Editor
  def run_named(name, args)
    public_send(name, *args)
  end
  include Edit
end

editor = Editor.new
editor.run_named("replace_in", ["one two", "one", "ONE"])
editor.run_named("replace_in", ["one two", /t\w+/, "TWO"])
