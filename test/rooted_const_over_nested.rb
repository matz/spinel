# `::Name` reads Object's constant: a class of the same name in the lexical
# namespace does not stand for it.
module Editor
  class Readline
    def library
      ::Readline.completion_append_character = nil
    rescue NameError => e
      e.message
    end

    def fresh = ::Readline.new
  end

  class Entry
    def root = ::Entry
    def local = Entry
  end
end

class Entry
end

puts Editor::Readline.new.library
begin
  Editor::Readline.new.fresh
rescue NameError => e
  puts e.message
end
p Editor::Entry.new.root
p Editor::Entry.new.local
