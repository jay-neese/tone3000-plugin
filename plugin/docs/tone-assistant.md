# Tone assistant

The right-hand panel builds and adjusts the current plugin instance's chain
from a description of a sound, artist or song. It uses the OpenAI Responses
API and the same TONE3000 catalog and loading functions as the tone browser.

## Try it

1. Open the custom Standalone or VST3 build and sign in to TONE3000 using the
   account menu. Use the preset bar's reset action for an empty chain.
2. Open **API settings**, enter your OpenAI API key and click **Verify / refresh**.
   The model dropdown remains empty until verification and discovery finish.
   Choose a compatible model available to your key. API usage is billed separately.
3. Enter a prompt such as **Set up a signal chain like Slash's guitar in
   Sweet Child O' Mine. Aim for the main riff; I use humbuckers.**
4. Watch the status line as the assistant searches and loads captures. Play
   through the chain, then try **less gain**, **more bite**, or **reduce fizz**.
   Save the result using the existing preset save button.

On Windows, a verified key is saved in Windows Credential Manager under
`TONE3000/OpenAI`, for the current Windows account. It is loaded and verified
again when the editor opens. **Forget key** removes the saved credential.
The key is masked and never stored in presets, project state, plaintext
preferences or logs. If credential storage fails, the panel reports it and
the key remains usable for this window. Other platforms currently use
session-only keys. The offline testbed never reads or writes real credentials.

Editing the key immediately clears discovered models and prevents sending
until verification succeeds. Verification checks access to `/v1/models`;
it does not guarantee inference permissions, credit availability or quota.
A transient verification failure preserves the saved credential for retry.
API settings start collapsed; a saved key still verifies in the background.

## Saved conversations

Chats are saved automatically after a prompt and after the assistant finishes.
**History** lists saved conversations by date and first prompt, with actions
to open or delete each one. **New chat** starts a blank conversation without
deleting previous chats or changing the signal chain. On startup the panel
starts blank; use History to reopen a previous conversation.

History is stored as local JSON in the app-data `TONE3000/tone-assistant-chats`
folder (`%APPDATA%/TONE3000/tone-assistant-chats` on Windows). It contains
conversation text and recent conversational context, not API credentials,
raw tool responses or audio. These files are plaintext and can be deleted
through History. They are separate from presets and DAW project state.
The testbed uses no real history directory.

Opening a saved chat does not reload its old tone: the next request uses
the current signal chain. Continuing a reopened chat saves a new copy,
preserving the original and avoiding overwrites between plugin instances.
The same limited recent context is sent to OpenAI as before; saving history
does not send the entire transcript on every request. Existing transcript
length limits still apply. Conversations from before this feature cannot
be recovered.

## Model choice and cost

The dropdown intersects your authenticated `/v1/models` response with two
reviewed, economical aliases: **GPT-6 Luna** (startup default) and **GPT-5.4 mini**.
Both document Responses function calling and structured outputs.
Exact IDs are required: dated duplicates, speech/healthcare variants, expensive
flagships and unreviewed models are hidden. Neither choice appears unless your
key's model list includes it. This verifies API compatibility, not subjective
tone quality or successful live inference on every account.

Each verification also fetches the public
[OpenAI pricing page](https://developers.openai.com/api/docs/pricing.md).
It reads Standard short-context text input/output rates, displays USD per
million tokens, and sorts by an example of 10,000 input + 1,000 output tokens.
Known prices appear first, unknown prices last. Missing published rates show **Price unavailable**.
The selected model's tooltip includes the pricing retrieval time. Use
**Verify / refresh** to update during a session. Prices are not cached across
restarts and retrieval/parsing failure never presents stale prices as current.

The example is not a per-tone quote. Actual charges depend on input/output,
reasoning tokens, cache reads/writes, context length and discounts. The public
pricing document is not a versioned pricing API: a format change can require
a parser update. Failure leaves the models usable with unknown prices.

Remaining-credit UI is intentionally omitted: regular API keys cannot retrieve
a supported prepaid balance endpoint. No billing/admin credential is requested.

The assistant groups block, master and EQ adjustments into one tool call,
instead of requiring a separate model round trip per knob. It validates all
edits before starting; a backend failure stops the batch and reports which
earlier edits were applied. Search descriptions are short excerpts, with
fuller detail retrieved for the selected tone. Model variations are paged
24 at a time and cached within the turn. Load results return a compact
confirmation rather than resending the whole chain. Only the last four
conversation exchanges are included with a new prompt, along with current
chain settings. The visible transcript remains available.

Requests use low reasoning effort, concise replies and a stable prompt-cache
routing key. Cache hits are managed by OpenAI and are not guaranteed.
Saving a successful tone as a preset lets you reload it without an AI call.

Prompts, a limited chain/control snapshot, catalog descriptions and tool
results are sent to OpenAI. Guitar audio, local model paths and TONE3000
credentials are not sent. Requests set `store: false`; this is not a promise
of zero retention by the API provider. The API key is sent only to OpenAI's
fixed HTTPS endpoint, with redirects disabled.

## Behavior and limits

### Local usage logs

Usage is logged without adding anything to the interface. Each new prompt
creates a JSON file under the app-data `TONE3000/tone-assistant-usage` folder
(`%APPDATA%/TONE3000/tone-assistant-usage` on Windows). Files contain timestamps,
the selected model, per-call HTTP status and latency, requested tool names,
reported input/output/reasoning tokens, cache reads and cache-write breakdowns,
and per-prompt totals. They exclude prompts, conversation text, credentials,
tool arguments, raw responses and audio. Files are independent of chat history;
delete this folder's files to clear usage logs. No automatic retention limit
is applied. No extra API requests are made for logging.

Cost estimates use the Standard short-context rates fetched during existing
key verification, including cached input and cache-write prices where known.
Each log includes that pricing snapshot and its retrieval timestamp. Estimates
are not invoices and exclude account-specific discounts. Missing pricing,
unknown tiers/models, long-context requests and unavailable usage produce null
estimates rather than invented charges. Known subtotals and completeness flags
are recorded separately. Reasoning tokens are already part of output usage and
are not charged a second time in the estimate.

Cancellation/timeouts do not guarantee that the server stopped billing. Late
responses update their original prompt's log if they arrive while the transport
is alive, without executing their tools. Closing the editor may prevent those
responses from arriving; pending/missing usage remains incomplete. An abrupt
process exit may leave a record marked running. Logging starts with this build
and cannot reconstruct earlier usage. Tests use temporary log directories.

### Tone actions

- The assistant searches compatible NAM A2 captures and IRs. Tone and model
  IDs must originate in catalog results; model URLs come from TONE3000,
  never from generated tool arguments.
- Downloads run through the existing authenticated background loader.
  A load tool completes only when the selected model is loaded, or returns
  an error when the block fails, disappears or changes model.
- Available changes: append/replace a block, block gain/mix/bypass, six-band
  pre/post EQ, master input/output, bass/mid/treble, and noise gate.
  It does not change interface routing, calibration or stereo mode.
- Captures have fixed original amp settings. Selecting captures plus gain
  and EQ approximates a requested recording; this version does not analyze
  audio or guarantee an exact match. General delay, chorus and wah are not
  available as assistant tools.
- A turn is bounded to 24 model requests and 8 blocks per lane. Requests
  and downloads have timeouts. **Stop** prevents subsequent tool actions;
  downloads already started can finish. Applied edits remain visible and
  the plugin's existing Undo applies. A whole chat turn is not one atomic
  undo step; master parameters retain the plugin's existing host-automation
  behavior.
- Missing key/sign-in, connection failures, rate/credit limits and model
  access problems appear in the panel. Failed downloads remain visible in
  the chain for retry or Undo. There is no automatic rollback of a partial
  chain.

## Implementation and validation

### Windows ASIO builds

The standalone needs the Steinberg ASIO SDK at build time to offer ASIO in
System Settings. Installing a Focusrite driver alone does not enable ASIO
in a binary compiled without it. Download the SDK from
<https://www.steinberg.net/asiosdk>, extract it into the ignored `libs/`
directory and configure with the directory containing `common/iasiodrv.h`:

```powershell
cmake -S . -B build -DASIO_SDK_PATH=libs/asiosdk/ASIOSDK
cmake --build build --config Release --target TONE3000_Standalone TONE3000_VST3
```

Confirm configuration reports **ASIO enabled**. In the rebuilt standalone,
choose **System Settings → Audio Driver → ASIO**, then **Focusrite USB ASIO**
as the device. The VST3 uses its DAW's audio driver settings.

### Assistant implementation

`services/ToneChat` owns the bounded tool loop and validates every mutation
before calling `Backend`. All state changes run on the JUCE message thread;
network requests use `HttpTransport`. `views/ToneChatPanel` owns the masked
connection controls and transcript. The panel has its own 320-pixel column
beside the original 1024-pixel plugin layout.

`UiTestbed --selftest` includes scripted Responses API and catalog tests for
the blank-chain flow, load completion/failure, invalid IDs and numeric
values, grouped-edit validation/partial failure, compact catalog pagination,
bounded history, priced model selection, cancellation, late callbacks and credential handling. These are
offline integration tests; a live acceptance run requires the user's
TONE3000 sign-in and OpenAI API access.
