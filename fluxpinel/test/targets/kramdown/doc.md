# The log of a small server

This page tells how the server writes its log. It has *emphasis*,
**strong text**, `inline code` and a [link](https://example.com/log "The log").

## The fields

1. The time of the request
2. The path, as in `GET /items/42`
3. The status

- A line has one request.
- A line ends with a newline.
  - A nested item has 2 spaces.
  - A second nested item.

> A quote has a marker at the start of each line.
> The second line of the quote.

## An example

~~~ ruby
def status_of(line)
  line.split(" ")[2].to_i
end
~~~

    An indented block is code too: 1 < 2 && 3 > 2

| Field  | Type    | Example      |
|--------|---------|--------------|
| time   | String  | `12:00:01`   |
| status | Integer | 404          |

Term
: The definition of the term.

A line with a footnote.[^1] An entity: &copy; 2026. A break follows.

* * *

![A picture](picture.png)

The abbreviation HTML has a title.

*[HTML]: HyperText Markup Language

[^1]: The text of the footnote.
