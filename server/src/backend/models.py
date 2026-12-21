from pydantic import BaseModel, Field


class Order(BaseModel):
    # Examples pre-fill the request body in /docs
    id: str = Field(max_length=36, examples=["42"])
    name: str = Field(max_length=40, examples=["Åsa"])
    item: str = Field(max_length=40, examples=["Kopp"])
    color: str = Field(max_length=40, examples=["Röd"])
