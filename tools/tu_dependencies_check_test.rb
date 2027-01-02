#!/usr/bin/env ruby
# frozen_string_literal: true

require "tmpdir"
require_relative "tu_dependencies_check"

D = TuDependencies
def rejects(pattern)
  yield
rescue RuntimeError => e
  raise unless pattern.match?(e.message)
else
  abort "expected failure matching #{pattern.inspect}"
end

def expect(errors, pattern)
  raise "missing #{pattern.inspect} in #{errors.inspect}" unless errors.any? { |s| pattern.match?(s) }
end

roles = { "a.o" => "solve", "backend.o" => "emit", "entry.o" => "driver",
          "diag.o" => "report", "safe.o" => "base", "record.o" => "facts", "lower.o" => "lower" }
text = File.binread(D::MATRIX)
rules = D.matrix(text)
rejects(/invalid row/) { D.matrix(text + "base\tbase\n") }
rejects(/invalid row/) { D.matrix(text.sub("base\tbase", "base\tbase unknown")) }
rejects(/expected exactly/) { D.matrix(text.delete_suffix(text.lines.last)) }
rejects(/malformed/) { D.allowances(D::EXTRA, "a.o helper\n") }
rejects(/duplicate/) { D.allowances(D::EXTRA, "a.o helper backend.o\n" * 2) }

edge = %w[a.o helper backend.o]
allowed = Set[edge]
raise unless D.check(roles, rules, allowed, [edge, %w[lower.o get record.o], ["a.o", "malloc", nil]]).empty?
expect(D.check(roles, rules, allowed, []), /stale/)
expect(D.check(roles, rules, allowed, [%w[a.o helper entry.o]]), /helper.*entry/)
expect(D.check(roles, rules, allowed, [%w[diag.o helper backend.o]]), /diag.*backend/)
expect(D.check(roles, rules, allowed, [%w[safe.o g_state entry.o]]), /g_state.*entry/)
# Even explicitly listing the last edge must not launder a path from
# a clean consumer to the solver. Include a cycle among clean objects.
end_edge = %w[safe.o solve a.o]
path = [%w[lower.o get record.o], %w[record.o lookup safe.o], %w[safe.o loop safe.o], end_edge]
errors = D.check(roles, rules, Set[end_edge], path)
expect(errors, /lower\.o --get--> record\.o --lookup--> safe\.o --solve--> a\.o/)
expect(errors, /safe\.o \(base\).*solve.*a\.o/)

rows = "source\trole\tbuild\nsrc/a.c\tsolve\tcore\nsrc/rbs_map.c\tparse\trbs\nsrc/trace.c\treport\ttrace\n"
units = TuOwners.parse(rows)
objects = %w[build/csrc/a.o]
raise unless D.owners(units, objects, false) == { "a.o" => "solve" }
rejects(/missing.*rbs_map/) { D.owners(units, objects, true) }
rejects(/unowned/) { D.owners(units, objects + ["other/a.o"], false) }

# Use actual Git trees. No history, remote, git identity or builds needed.
# Do not inherit the invoking repository's index in the fixture.
%w[GIT_DIR GIT_INDEX_FILE GIT_WORK_TREE GIT_COMMON_DIR GIT_OBJECT_DIRECTORY].each { |name| ENV.delete(name) }
Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    D.git("init", "-q")
    Dir.mkdir("tools")
    File.write(D::FRONT, "a.o helper codegen.o\n")
    File.write(D::HEADERS, "src/main.c codegen.h driver\n")
    lists = { D::FRONT => Set[%w[a.o helper codegen.o]], D::HEADERS => Set[%w[src/main.c codegen.h]],
              D::EXTRA => Set[%w[a.o before entry.o]] }
    snapshot = lambda do
      D.git("add", "tools")
      D.git("write-tree").strip
    end
    first = snapshot.call
    raise unless D.history(first, units, rules, lists).empty?
    swapped = lists.merge(D::FRONT => Set[%w[a.o other codegen.o]])
    expect(D.history(first, units, rules, swapped), /new allowance.*other/)
    File.write(D::CHECKER, "")
    rejects(/tu_dependencies\.allow/) { D.history(snapshot.call, units, rules, lists) }
    File.write(TuOwners::PATH, rows)
    File.write(D::MATRIX, text)
    File.write(D::EXTRA, "a.o before entry.o\n")
    base = snapshot.call
    raise unless D.history(base, units, rules, lists).empty?
    raise unless D.history(base, units, rules, lists.merge(D::EXTRA => Set.new)).empty?
    rejects(/rev-parse/) { D.history("missing-base", units, rules, lists) }
    swapped = lists.merge(D::EXTRA => Set[%w[a.o before backend.o]])
    expect(D.history(base, units, rules, swapped), /new allowance.*backend/)
    grown = lists.merge(D::HEADERS => Set[%w[src/helper.c codegen.h]])
    expect(D.history(base, units, rules, grown), /new allowance.*helper/)
    moved = TuOwners.parse(rows.sub("solve", "driver"))
    expect(D.history(base, moved, rules, lists), /ownership changed/)
    more = TuOwners.parse(rows + "src/b.c\treport\tcore\n")
    expect(D.history(base, more, rules, lists), /privileged report/)
    wider = rules.merge("solve" => rules.fetch("solve") + ["emit"])
    expect(D.history(base, units, wider, lists), /new permission solve -> emit/)
  end
end
puts "tu-dependencies-check-test: pass"
