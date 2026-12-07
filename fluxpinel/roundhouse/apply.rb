# Changes the Spinel output of Roundhouse for an application, for the
# console:
#
#   ruby roundhouse/apply.rb APP
#
# APP is the output directory of `roundhouse --target spinel`. The script
# changes APP/main.rb, writes console.rb with the models of the application
# and copies kernel/fluxpinel.rb into APP. It writes APP/.fx-ext-class, the
# classes of the `--ext-class` of the host build. Each change finds its
# anchor line in main.rb. When an anchor is not there exactly once, the
# script stops and changes nothing, so a change of the Roundhouse output
# cannot put a change in the wrong place.

FX = File.expand_path("..", __dir__)

blog = ARGV[0] or abort "usage: ruby #{$0} APP"
main = File.join(blog, "main.rb")
src = File.read(main)
abort "apply: #{main} has the changes already" if src.include?("Fluxpinel demo:")

lines = src.lines

# The classes of app/models that have a superclass, each with its full name,
# the name of the superclass as written, the modules and classes around it
# and its file. Roundhouse writes one `module` or `class` to a line and
# indents each body, so the indent of a line gives what is around it.
classes = Dir.glob(File.join(blog, "app/models/**/*.rb")).sort.flat_map do |file|
  open = []
  File.foreach(file).filter_map do |line|
    head = line.match(/\A(\s*)(module|class)\s+([A-Z][\w:]*)(?:\s*<\s*([\w:]+))?/) or next
    open.pop while open.any? && open.last[0] >= head[1].size
    around = open.map { |_, name| name }
    open << [head[1].size, head[3]]
    next unless head[2] == "class" && head[4]
    { name: (around + [head[3]]).join("::"), parent: head[4], around: around, file: file }
  end
end

# The classes of records: a class whose line of superclasses goes up to
# ActiveRecord::Base. The class right under ActiveRecord::Base
# (ApplicationRecord) is the abstract one, and is not in the list. A
# superclass is looked for as Ruby does, from the innermost name around the
# class outward.
by_name = classes.to_h { |c| [c[:name], c] }
parent_of = lambda do |c|
  c[:around].size.downto(0).map { |n| (c[:around][0, n] + [c[:parent]]).join("::") }
            .find { |name| by_name[name] || name == "ActiveRecord::Base" }
end
record = lambda do |c, seen = []|
  parent = parent_of.(c)
  next false if parent.nil? || seen.include?(c[:name])
  parent == "ActiveRecord::Base" || record.(by_name[parent], seen + [c[:name]])
end
records = classes.select { |c| record.(c) && parent_of.(c) != "ActiveRecord::Base" }.sort_by { |c| c[:name] }
# The models with a table: Roundhouse writes NAME_row.rb beside NAME.rb for
# each one. A class of single table inheritance has none, and neither has a
# file that opens a model again (user/avatar.rb).
models = records.select { |c| File.exist?(c[:file].delete_suffix(".rb") + "_row.rb") }.map { |c| c[:name] }
abort "apply: #{blog}/app/models has no model with a file *_row.rb (see ROUNDHOUSE_COMMIT)" if models.empty?

# console.rb, with a `when` for each model in place of each `# arms:` line.
console = File.readlines(File.join(__dir__, "console.rb"))
arms = console.grep(/\A\s*# arms: /).size
abort "apply: console.rb has #{arms} lines `# arms:`, not 3" unless arms == 3
console = console.flat_map do |line|
  arm = line.match(/\A(\s*)# arms: (.*)\n\z/) or next [line]
  models.map { |name| "#{arm[1]}when \"#{name}\" then #{arm[2].sub("MODEL", name)}\n" }
end

# The index of the line that is text. Stops when not exactly one line is.
def anchor(lines, text)
  found = lines.each_index.select { |i| lines[i].chomp == text }
  return found[0] if found.size == 1
  abort "apply: main.rb has #{found.size} lines `#{text}`, not 1 (see ROUNDHOUSE_COMMIT)"
end

boot = anchor(lines, 'require_relative "boot"')
start = anchor(lines, "  def self.start(argv)")
name = anchor(lines, "    Tep::APP.name = Rails.application.global_id_app")
abort "apply: the anchors of main.rb are not in order" unless boot < start && start < name

# The server starts in Main.start of Roundhouse, which the host build
# calls as an entry after the top level of the kernel. The console starts
# in that method, before the server. Insert from the bottom up, so each
# index stays right.
lines.insert(name + 1, <<~RUBY.gsub(/^(?=.)/, "    "))
  # Fluxpinel demo: FLUXPINEL_CONSOLE=PORT opens the console on
  # 127.0.0.1:PORT.
  console_port = ENV["FLUXPINEL_CONSOLE"].to_s.to_i
  if console_port > 0
    Thread.new do
      Console.listen(console_port)
    end
  end
RUBY
lines.insert(start, "  #: (Array[String]) -> untyped\n")
lines.insert(boot + 1, "require_relative \"console\"\n")

File.write(main, lines.join)
File.write(File.join(blog, "console.rb"), console.join)
File.write(File.join(blog, "fluxpinel.rb"), File.read(File.join(FX, "kernel/fluxpinel.rb")))
# The classes whose methods IRB calls by name through the table of
# --ext-class: the classes of records, and the classes of Active Record
# whose objects their methods answer (a Relation of Article.all). Each name
# starts at the top level (`::Message`): the runtime of Roundhouse has
# classes of the same last name in its modules.
ext = records.map { |c| c[:name] }.uniq + %w[ActiveRecord::Base ActiveRecord::Relation]
# An application that makes a Pathname has the class in its kernel, and the
# interpreter then has no Pathname of its own. IRB makes one for its history
# file, so the class needs its row of `new` in the table.
uses_pathname = Dir.glob(File.join(blog, "{app,runtime}/**/*.rb")).any? do |file|
  File.foreach(file).any? { |line| !line.match?(/\A\s*#/) && line.match?(/\bPathname\.new\b/) }
end
ext << "Pathname" if uses_pathname
File.write(File.join(blog, ".fx-ext-class"), ext.map { |name| "::" + name }.join(",") + "\n")
puts "apply: changed #{main} (models: #{models.join(", ")})"
