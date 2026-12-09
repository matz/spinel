# List#search, List#complete, List#get_candidates, stacked summarize/compsys
# deduplication, bash completion, Officious, DefaultList, and lazy stdlib hooks.
require "optparse"

p OptionParser::Officious.keys.sort
p OptionParser::Officious["help"].class
p OptionParser::DefaultList.short.key?("-")
p OptionParser::DefaultList.long.key?("")
p OptionParser::DefaultList.atype.key?(Integer)

p1 = OptionParser.new("Usage: app [options]")
p1.on("-v", "--verbose", "Base verbose") {}
p1.on("-n", "--name=NAME", %w[alice bob], "User name") {}

# Push a second list shadowing -v / --verbose to verify shared sdone/ldone.
p1.new
p1.on("-v", "--verbose", "Top verbose") {}
p1.on("-q", "--quiet", "Quiet mode") {}

puts "--- help ---"
puts p1.help

puts "--- compsys ---"
out = +""
p1.compsys(out, "app")
puts out

puts "--- candidate ---"
p p1.candidate("--v")
p p1.candidate("--name=a")
p p1.candidate("-q")

puts "--- list dispatch ---"
list = p1.top
p list.search(:short, "v").switch_name
p list.search("short", "q").switch_name
p list.search(:long, "verbose").switch_name
p list.search("long", "quiet").switch_name
p list.search(:atype, Integer)
p list.complete(:long, "verb").first
p list.complete("long", "qui").first
cands = nil
list.get_candidates(:long) { |ks| cands = ks.sort }
p cands
cands2 = nil
list.get_candidates("short") { |ks| cands2 = ks.sort }
p cands2

%i[bogus nope].each do |bad|
  begin
    list.search(bad, "x")
  rescue NoMethodError => e
    p [:search_err, e.class]
  end
end
begin
  list.complete(:atype, "x")
rescue NoMethodError => e
  p [:complete_err, e.class]
end
begin
  list.get_candidates(:bogus) { |_| }
rescue NoMethodError => e
  p [:candidates_err, e.class]
end

puts "--- environment ---"
ENV["OPTPARSE_DISPATCH_TEST_ENV"] = "--name 'alice'"
got = nil
p2 = OptionParser.new do |o|
  o.on("--name=NAME") { |v| got = v }
end
p2.environment("OPTPARSE_DISPATCH_TEST_ENV")
p got

puts "--- pp ---"
require "pp"
pp_out = PP.pp(p2, +"")
p pp_out.include?("OptionParser") && pp_out.include?("--name")
