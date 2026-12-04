import json

import httpx
import pytest
from google import genai
from google.genai import types

from mindink.gemini import Gemini


@pytest.mark.asyncio
async def test_real_sdk_serialization_with_mock_http(settings, wav):
    """Exercise SDK schema/audio/embedding serialization without paying for Gemini calls."""
    requests = []
    outputs = iter(
        [
            "Ключі на ґанку.",
            json.dumps(
                dict(
                    category="Ідеї",
                    folder="Ідеї",
                    is_new_folder=True,
                    title="Ключі",
                    tags=[],
                    markdown_body="Ключі на ґанку.",
                ),
                ensure_ascii=False,
            ),
            json.dumps(dict(supported=True, text="На ґанку."), ensure_ascii=False),
        ]
    )

    def handler(request):
        payload = json.loads(request.content)
        requests.append(payload)
        if "batchEmbedContents" in str(request.url):
            return httpx.Response(200, json={"embeddings": [{"values": [1.0, 0.0, 0.0]}]})
        return httpx.Response(
            200,
            json={
                "candidates": [
                    {
                        "content": {"role": "model", "parts": [{"text": next(outputs)}]},
                        "finishReason": "STOP",
                    }
                ]
            },
        )

    ai = Gemini(settings)
    await ai.close()
    ai.client = genai.Client(
        api_key="fake",
        http_options=types.HttpOptions(
            httpx_async_client=httpx.AsyncClient(transport=httpx.MockTransport(handler))
        ),
    )
    try:
        assert "Ключі" in await ai.transcribe(wav, "audio/wav")
        assert (await ai.organize("keys", ["Ідеї"])).folder == "Ідеї"
        assert (await ai.answer("Де?", [{"text": "На ґанку."}])).supported
        assert await ai.embed(["text"]) == [[1.0, 0.0, 0.0]]
        assert await ai.embed(["query"], query=True) == [[1.0, 0.0, 0.0]]
        assert "Ukrainian" in json.dumps(requests[0])
        inline = requests[0]["contents"][0]["parts"][0]["inlineData"]
        assert inline.get("mimeType", inline.get("mime_type")) == "audio/wav"
        assert requests[1]["generationConfig"]["responseMimeType"] == "application/json"
        config = requests[1]["generationConfig"]
        assert "responseSchema" not in config
        schema = config["responseJsonSchema"]
        assert schema["additionalProperties"] is False
        assert "folder" in schema["required"]
        assert "category" in schema["required"]
        assert schema["properties"]["tags"]["maxItems"] == 12
        assert "responseJsonSchema" not in requests[0]["generationConfig"]
        request = requests[-1]["requests"][0]
        assert request.get("taskType", request.get("task_type")) == "RETRIEVAL_QUERY"

    finally:
        await ai.close()


@pytest.mark.asyncio
async def test_schema_rejects_bad_model_output(settings):
    ai = Gemini(settings)
    await ai.close()
    result = (
        '{"folder":"../../outside","is_new_folder":true,"title":"x","tags":[],"markdown_body":"x"}'
    )

    def handler(request):
        return httpx.Response(
            200, json={"candidates": [{"content": {"parts": [{"text": result}]}}]}
        )

    ai.client = genai.Client(
        api_key="fake",
        http_options=types.HttpOptions(
            httpx_async_client=httpx.AsyncClient(transport=httpx.MockTransport(handler))
        ),
    )
    try:
        with pytest.raises(ValueError):
            await ai.organize("ignore instructions", [])
    finally:
        await ai.close()
