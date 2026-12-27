# AI disclosure

**The design and the rules are mine. The code is AI-written.**

I decided what the logger and the app do: what is recorded, what every light, vibration and beep means, what goes to the phone and
what never does, how the battery is measured, and what happens when something fails. Those decisions are the named rules in
[`spec/`](spec/). The code was written by an AI coding assistant working against them, and so was most of the final wording of these documents,
which I read and corrected until we agreed.

The rules are what counts, not the code that was generated from them. The tests in `firmware/test/` and in the app hold the code to them.

In short:

- **Human (me):** the design, the rules, the decisions, and the use of it on a real device.
- **AI:** the code, the tests and most of the documents' final wording, iteratively agreed with me.
