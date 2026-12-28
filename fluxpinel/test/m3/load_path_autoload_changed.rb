# A to_path of $LOAD_PATH that removes or defines the constant of an autoload
# while its file is looked for: the lookup goes on with the file, as in CRuby
require "tmpdir"
module M; end
class Changing
  def initialize(&change) = @change = change

  def to_path
    change, @change = @change, nil
    change&.call
    "/nodir"
  end
end
def t(l)
  r = begin; yield; rescue Exception => e; "#{e.class}: #{e.message.lines.first.chomp[0, 100]}"; end
  puts "#{l} #{r.inspect}"
end
remove = -> { M.send(:remove_const, :X) }
define = -> { M.const_set(:X, 5) }
nothing = -> { }
Dir.mktmpdir do |d|
  files = {
    "none" => "puts 'none ran'",
    "defines" => "class M::X; F = 1; end; puts 'defines ran'",
    "raises" => "raise 'in the file'",
    "missing" => nil,
  }
  { nothing:, remove:, define: }.each do |change, code|
    files.each do |file, source|
      # CRuby's own answer varies here: now and then the constant a file defines
      # over a removed autoload is said to be private
      next if change == :remove && file == "defines"
      i = 0
      try = lambda do |label, &use|
        name = "lp_#{change}_#{file}_#{i += 1}"
        File.write("#{d}/#{name}.rb", source) if source
        M.send(:remove_const, :X) if M.const_defined?(:X, false) || M.autoload?(:X)
        $LOAD_PATH.replace([Changing.new(&code), d])
        M.autoload(:X, name)
        t("#{change} #{file} #{label}") { use.call }
        t("  then") { M.const_defined?(:X, false) && M::X.class }
      end
      try.("module") { module M; module X; end; end }
      try.("class") { module M; class X; Z = 1; end; end; M::X.constants.sort }
      try.("read") { M::X.class }
      try.("const_get") { M.const_get(:X).class }
      try.("autoload?") { M.autoload?(:X).class }
    end
  end
end
