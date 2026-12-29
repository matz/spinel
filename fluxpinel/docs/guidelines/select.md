# Guideline: the rules of `xpin compile --select`

This document gives the rules for the part of `xpin compile --select`
that decides which places of a program go to the interpreter.
[design.md](../design.md), section 3.3.22, describes how the part works.
[boundary.md](boundary.md) tells what compiled code and the interpreter
see of each other.

## Terms

- **A select build** is a build of `xpin compile --select FILE`. The
  interpreter runs only the places that spinel refuses, and spinel
  compiles the rest.
- **A refusal** is one line of the output of spinel. It says that spinel
  does not compile a node of the program.
- **A place** is a node of the program that the interpreter runs in a
  select build: a call or a statement. Most places come from a refusal.
- **A rewrite rule** changes one kind of place into a call of the
  interpreter. It is one file of `lib/fluxpinel/xpin/select/rules/`.
- **To leave a place** is to decide that the rewrite rule does not
  change it.
- **No choice** is the end of the select build. The interpreter then
  runs all of the program in the binary. The command prints the reason
  in one line.

## Rules

1. **spinel decides what it compiles.** The select part has no list of
   the forms that spinel compiles. A rewrite rule starts from a refusal
   of spinel. When a rewrite rule changes a node that spinel does not
   refuse, `design.md` gives the reason.
2. **The select part does not change spinel.** It changes the source
   before spinel reads it. A change of the compiler of spinel for a
   rewrite rule is a change of spinel, and it follows the
   `CONTRIBUTING.md` of spinel.
3. **A rewrite rule changes only a form that keeps its meaning.** The
   only difference that a rewrite can have from the result of CRuby is
   one that the command prints (rule 5). In each other case, the rewrite
   rule leaves the place. When you are not sure, leave the place.
4. **A program with a place that its rewrite rule leaves gets no
   choice.** A binary in which the interpreter runs all of the program
   is slow and correct. Do not make a fast binary that gives a wrong
   result. One case is different: a rewrite rule can change other nodes
   together with the node of a refusal. When it leaves one of those
   nodes, the build goes on, and the command prints the reason. No
   choice is the safe answer of the present state. It is not the goal
   ([concept.md](concept.md), "The balance").
5. **A new rewrite rule that changes a behavior makes the command print
   the line and the reason.** A method or a module that only the
   interpreter has is an example. Section 3.3.22 of `design.md`
   describes the difference too. That section also names the present
   differences that have no printed line.
6. **A rewrite rule changes one node of the line of a refusal.** When
   the line has two nodes that the rewrite rule can take, the select
   part changes none. A rewrite of the wrong node changes what the
   program does.
7. **A rewrite keeps the count of the lines.** The new text has as many
   lines as the node. A line number in a message of spinel or in a
   backtrace then fits the file of the user.
8. **The rewrite of a rewrite rule reads the node and the file of the
   node only.** It knows no other rewrite rule and no step of the build.
   One check is different: the rewrite rule of `include` reads the
   places of the whole program at the end of the build. A new kind of
   place is a new file in `rules/` and a new row of the list in
   `rules.rb`.
9. **A new rewrite rule tells in `design.md` how spinel classifies the
   refusal.** The `docs/limitations.md` of spinel has the classes. When
   it has no entry for the refusal, say so. When spinel compiles the
   form later, remove the rewrite rule.
10. **A new rewrite rule has three kinds of test.** The first is a form
    that the rewrite rule changes. The second is a form that it leaves.
    The third calls the result from the compiled part and from the
    interpreter. Add a program to `test/xpin/select` and its checks to
    `test/xpin.rb`. `make test-xpin` runs them. Where the two parts
    differ by design, the check compares with the difference that
    `design.md` describes. "The steps for a new rewrite rule" below
    gives the steps with `make select-agree`.
11. **A rewrite rule that asks the user for a way to write code adds a
    section to [app_guide.md](../app_guide.md).** The section tells how
    the user writes the code, so that the rewrite rule does not leave
    the place.
12. **A node that spinel does not refuse and that gives different
    results in the two parts is a defect.** Make the two results the
    same, or make the command print the line and the reason. Do not
    accept a different result that the command does not print. Section
    3.3.22 of `design.md` names the known nodes of this kind.

## Reasons

- spinel changes each day. A list of the forms that spinel compiles is
  soon out of date. Such a list gives the interpreter a place that
  spinel compiles, or it does not see a place that spinel refuses.
- The purpose of a select build is speed. The binary with no choice is
  correct already. A select build thus has no reason to be less correct.
- A user learns from the output of the command which lines the
  interpreter runs. A user cannot find a difference that the output
  does not name.

## The steps for a new rewrite rule

1. Run `make select-agree` (`design.md`, section 4.1). The file
   `build/select-agree/reasons.tsv` counts the programs for each reason
   that ends the choice. Choose a kind of place from it.
2. Write the rewrite rule. `takes?` reads the refusal. `target` gives
   the kind and the name of its node. `rewrite` gives the new text of
   the node, or the reason to leave the node. Use `EvalWith.edit` for a
   node that the interpreter runs with the locals of its place.
3. Run `xpin compile --select --dry-run --rewritten DIR FILE` on a
   program with such a place. Read the new text in `DIR`.
4. Add the tests of rule 10, and the texts of rules 5, 9 and 11.
5. Run `make select-agree` again. The diff of `tools/select_agree.txt`
   shows the programs that the rewrite rule adds. A name that leaves the
   list is a program that the rewrite rule breaks.

## What a change must not do

- Do not make a rewrite that can change the meaning in a way that the
  command does not print, to remove a refusal.
- Do not add a branch for a form that is "probably" safe, to leave
  fewer places.
- Do not read other files or the whole program in the rewrite of a
  rewrite rule.
- Do not guess data that the line of a refusal does not have, such as
  the column of the node.

## Not decided

- A general check that finds each node of rule 12. A check for one
  known node is not this item.
- The mechanism that gives only the method or the file around a left
  place to the interpreter, as an alternative to no choice. `concept.md`
  gives the direction.

A contributor does not decide these items in a pull request. Open an
issue and ask.
